// Landscaping crews (city/CityServices.h).
//
// Modelled on the small lawn-care crews that work a city's house blocks from
// spring to fall: a pickup towing an open utility trailer with the mower on
// it, three workers. One rolls the walk-behind mower down the trailer's ramp
// and mows round the house; one edges along the sidewalk and the lot lines
// with a string trimmer; once the mowing's done the third blows the clippings
// off the sidewalk and the front walk. Then the mower goes back up the ramp
// and they drive to the next yard. Weekdays, 8 AM to 5 PM, a house near the
// player now and then (Kaskaw's calendar has no seasons yet).

#include "CityServices.h"

#include "../Random.h"
#include "../weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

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
bool near(const Pedestrian& p, glm::vec2 at, float within) { return glm::length(flat(p.position) - at) < within; }

constexpr float kYardFrom = 8.0f, kYardTo = 17.0f;
constexpr float kTrailerLength = 3.6f; // the trailer behind the pickup (box and tongue)
constexpr float kMowerSpeed = 0.95f;

// The crew's jobs.
enum YardStage {
    MowRamp = 120, MowRoll, MowLap, MowBack, MowLoad,   // the mower
    TrimWalk, TrimEdge, TrimBack,                       // the string trimmer
    BlowWait, BlowWalk, BlowBack,                       // the leaf blower
    RakeLap, LawnBlow, BagUp,                           // autumn S11: the fall cleanup
    YardDone,
};

// A house lot on a street side of the block: the lot's corners (front left, front right, back
// right, back left as you face it from the street), and the kerb face it's on.
struct Yard {
    uint64_t id = 0;
    Face face;
    glm::vec2 corner[4];
    float along = 0.0f; // its middle, along the face
    float front = 0.0f; // kerb to the lot's front edge
};

void yardsOnBlock(const World& w, int bx, int bz, std::vector<Yard>& out)
{
    out.clear();
    if (!cityPickup(w, bx, bz))
        return;
    const BlockPlan plan = w.planBlock(bx, bz);
    FaceGeometry faces[4];
    for (int k = 0; k < 4; ++k)
        faces[k] = faceGeometry(w, {bx, bz, k});
    for (const Lot& lot : plan.lots) {
        if (lot.place != PlaceId::None || lot.utility || lot.fuel || lot.shop != ShopKind::None)
            continue;
        const float gaps[4] = {lot.z0 - plan.z0, plan.z1 - lot.z1, lot.x0 - plan.x0, plan.x1 - lot.x1};
        int side = -1;
        float best = 1e30f;
        for (int k = 0; k < 4; ++k)
            if (faces[k].street && gaps[k] < best) {
                best = gaps[k];
                side = k;
            }
        if (side < 0 || best > w.settings().sidewalkWidth + 4.0f)
            continue;
        const FaceGeometry& g = faces[size_t(side)];
        const glm::vec2 c{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
        Yard y;
        y.id = lot.seed;
        y.face = {bx, bz, side};
        y.along = glm::dot(c - g.from, g.drive);
        if (y.along < 8.0f || y.along > g.length() - 8.0f)
            continue;
        y.front = best;
        // The lot's corners, ordered from the street.
        const glm::vec2 pts[4] = {{lot.x0, lot.z0}, {lot.x1, lot.z0}, {lot.x1, lot.z1}, {lot.x0, lot.z1}};
        float halfW = 0.0f, depth = 0.0f;
        for (const glm::vec2& p : pts) {
            halfW = std::max(halfW, std::abs(glm::dot(p - c, g.drive)));
            depth = std::max(depth, std::abs(glm::dot(p - c, g.out)));
        }
        const glm::vec2 frontMid = c + g.out * depth;
        y.corner[0] = frontMid - g.drive * halfW;
        y.corner[1] = frontMid + g.drive * halfW;
        y.corner[2] = y.corner[1] - g.out * (2.0f * depth);
        y.corner[3] = y.corner[0] - g.out * (2.0f * depth);
        out.push_back(y);
    }
}

// Autumn S11: passes across the lawn from the back lot line to the front,
// side to side, ~0.8 m in from the edges: the rake's and the lawn blower's
// rows, driving the leaves toward the pile at the front.
constexpr int kLawnRows = 10;
glm::vec2 rowPoint(const Crew& c, int i)
{
    const int row = std::min(i, kLawnRows - 1);
    const float t = 0.1f + 0.8f * float(row) / float(kLawnRows - 1); // back to front
    const glm::vec2 left = glm::mix(c.lawnD, c.lawnA, t), right = glm::mix(c.lawnC, c.lawnB, t);
    const glm::vec2 across = right - left;
    const float len = glm::length(across);
    const glm::vec2 in = len > 1.6f ? across / len * 0.8f : glm::vec2(0.0f);
    return ((i % 2) == 0) ? left + in : right - in;
}

// The mower's lap: round the house, half a metre in from the lot's edges.
glm::vec2 lapPoint(const Crew& c, int i)
{
    const glm::vec2 corners[4] = {c.lawnA, c.lawnB, c.lawnC, c.lawnD};
    const glm::vec2 mid = 0.25f * (c.lawnA + c.lawnB + c.lawnC + c.lawnD);
    const glm::vec2 p = corners[size_t(i % 4)];
    const glm::vec2 in = mid - p;
    return p + (glm::length(in) > 1e-3f ? glm::normalize(in) * 0.7f : glm::vec2(0.0f));
}

} // namespace

int CityServices::landscaperTool(const Crew& c, size_t i, bool* running)
{
    if (running)
        *running = false;
    if (c.kind != CrewKind::Landscaper || i >= c.jobs.size())
        return 0;
    const int s = c.jobs[i].stage;
    if (s >= TrimWalk && s <= TrimBack) {
        if (running)
            *running = s == TrimEdge;
        return 1;
    }
    if ((s >= BlowWait && s <= BlowBack) || s == LawnBlow) {
        if (running)
            *running = s == BlowWalk || s == LawnBlow;
        return 2;
    }
    if (s == RakeLap) {
        if (running)
            *running = true;
        return 3;
    }
    return 0;
}

void CityServices::watchLeaves(const CityInput& in)
{
    // Autumn S11: once the leaves are well down (from mid October to the first
    // snow), crews do fall cleanups instead of mowing.
    m_fallCleanup = false;
    if (!in.weather)
        return;
    const weather::GroundWater& g = in.weather->groundAt(in.player);
    const float day = in.weather->dayOfYear();
    m_leafCover = g.leaves;
    m_fallCleanup = day > 280.0f && day < 352.0f && g.leaves > 0.08f && in.weather->leavesOnTrees() < 0.85f && g.snowDepth < 0.02f;
}

void CityServices::landscapeDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    m_yardCooldown -= 1.0f; // (once a second)

    if (weekday(m_clock) >= 5 || m_hour < kYardFrom || m_hour > kYardTo - 0.5f || crewsOut(CrewKind::Landscaper) > 0 ||
        m_yardCooldown > 0.0f)
        return;
    m_yardCooldown = 300.0f;
    (void)people;
    const glm::vec2 me = flat(in.player);
    // A block near the player, a different one each time.
    Random rng(hashOf(w.settings().seed, 0x1A4D, dayIndex(m_clock), int(m_hour * 4.0f)));
    for (int tries = 0; tries < 6; ++tries) {
        const float a = rng.range(0.0f, 2.0f * kPi), r = rng.range(20.0f, noticeRange * 0.8f);
        const glm::vec2 p = me + glm::vec2(std::sin(a), std::cos(a)) * r;
        if (startLandscapers(w, traffic, w.blockX(p.x), w.blockZ(p.y)))
            return;
    }
}

bool CityServices::sendLandscapers(const World& w, TrafficSystem& traffic, PedestrianSystem& /*people*/, glm::vec2 nearTo)
{
    const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
    for (int r = 0; r <= 3; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                if (std::max(std::abs(dx), std::abs(dz)) == r && startLandscapers(w, traffic, cbx + dx, cbz + dz))
                    return true;
    return false;
}

bool CityServices::startLandscapers(const World& w, TrafficSystem& traffic, int bx, int bz)
{
    if (m_pickupModel < 0)
        return false;
    std::vector<Yard> yards;
    yardsOnBlock(w, bx, bz, yards);
    const Yard* pick = nullptr;
    for (const Yard& y : yards)
        if (!m_yardsToday.count(y.id) && !m_yardClaimed.count(y.id)) {
            pick = &y;
            break;
        }
    if (!pick)
        return false;
    const FaceGeometry g = faceGeometry(w, pick->face);
    // Parked at the kerb with the trailer's back level with the lot.
    const glm::vec2 park = g.lane(std::clamp(pick->along + kTrailerLength + 3.0f, 8.0f, g.length() - 4.0f));
    glm::vec2 away = park - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    Crew& c = newCrew(CrewKind::Landscaper);
    TrafficAgent* a = traffic.spawnService(w, m_pickupModel, 0, park - g.drive * 170.0f, park, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.bx = bx;
    c.bz = bz;
    c.face = pick->face;
    c.yard = pick->id;
    c.lawnA = pick->corner[0];
    c.lawnB = pick->corner[1];
    c.lawnC = pick->corner[2];
    c.lawnD = pick->corner[3];
    c.fall = m_fallCleanup;
    c.raked = 0.0f;
    c.bags = 0;
    {
        // The pile goes on the lawn ~2 m in from the front, by the walk.
        const glm::vec2 front = 0.5f * (pick->corner[0] + pick->corner[1]), back = 0.5f * (pick->corner[2] + pick->corner[3]);
        const glm::vec2 inward = glm::length(back - front) > 1e-3f ? glm::normalize(back - front) : glm::vec2(0.0f);
        c.pileAt = front + inward * 2.0f + (pick->corner[1] - pick->corner[0]) * 0.18f;
        c.bagsWanted = std::clamp(int(std::round(2.0f + 9.0f * m_leafCover)), 2, 10);
    }
    m_yardClaimed.insert(pick->id);
    a->orders.speedCap = 12.0f;
    a->orders.pullOver = 1.2f;
    traffic.setDestination(w, *a, park, true);
    std::printf("[city] landscapers %u on their way to a yard on block %d,%d\n", c.id, bx, bz);
    return true;
}

void CityServices::stepLandscapers(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    const uint64_t yardId = c.yard;
    TrafficAgent* a = truckOf(traffic, c);
    auto release = [&]() {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
                p->activity = motion::Activity::None;
            }
        c.people.clear();
        c.jobs.clear();
        c.mowing = false;
    };
    if (!a) {
        release();
        if (c.phase != Crew::Phase::Leaving)
            m_yardClaimed.erase(yardId);
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw);
    const glm::vec2 ramp = flat(a->position) - f * (a->halfLength + kTrailerLength + 0.6f); // at the foot of the ramp
    const glm::vec2 onTrailer = flat(a->position) - f * (a->halfLength + kTrailerLength * 0.45f);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 120.0f && a->speed < 0.5f && glm::length(flat(a->position) - 0.5f * (c.lawnA + c.lawnB)) < 40.0f)) {
            if (c.phaseTime > 300.0f) {
                std::printf("[city] landscapers %u: never got to the yard, gave up (at %.0f,%.0f speed %.1f, %.0f m from the yard)\n", c.id,
                            double(a->position.x), double(a->position.z), double(a->speed),
                            double(glm::length(flat(a->position) - 0.5f * (c.lawnA + c.lawnB))));
                m_yardClaimed.erase(yardId);
                c.phase = Crew::Phase::Leaving;
            }
            return;
        }
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.mowerAt = onTrailer;
        c.mowerYaw = a->yaw + kPi;
        const ResponderLook looks[3] = {ResponderLook::Landscaper, ResponderLook::Landscaper2, ResponderLook::Landscaper};
        // In the fall: one rakes, one blows the lawn, one does the walks and waits to bag.
        const int stages[3] = {c.fall ? RakeLap : MowRamp, c.fall ? LawnBlow : TrimWalk, BlowWait};
        for (int i = 0; i < 3; ++i) {
            const glm::vec2 left{f.y, -f.x};
            const glm::vec2 at = flat(a->position) + f * (a->halfLength - 1.6f - float(i) * 0.9f) - left * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[i]), glm::vec3(at.x, 0.0f, at.y),
                                                      a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                c.jobs.push_back({});
                c.jobs.back().stage = stages[i];
            }
        }
        if (c.people.empty())
            c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    // The truck and trailer take up the kerb lane: a work zone round them.
    {
        WorkZone z;
        z.centre = flat(a->position) - f * (kTrailerLength * 0.5f);
        z.forward = f;
        z.halfLength = a->halfLength + kTrailerLength * 0.5f + 0.5f;
        z.halfWidth = 1.4f;
        m_workZones.push_back(z);
    }
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        std::printf("[city] landscapers %u: crew gone, the yard's left half done\n", c.id);
        m_yardClaimed.erase(yardId);
        c.mowing = false;
        c.mowerOff = false;
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    const glm::vec2 frontMid = 0.5f * (c.lawnA + c.lawnB);
    c.mowing = false;
    bool allDone = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (!working(p)) {
            allDone = false;
            continue;
        }
        j.time += dt;
        switch (j.stage) {
        case MowRamp:
            // The trailer's gate let down as a ramp; the mower rolled off it.
            goTo(*p, ramp, 1.3f, 0.4f);
            faceTo(*p, flat(a->position));
            doing(*p, Pedestrian::Action::None);
            if (near(*p, ramp, 0.7f) || j.time > 30.0f) {
                c.ramp = std::min(1.0f, c.ramp + dt / 2.0f);
                if (c.ramp >= 1.0f) {
                    c.mowerOff = true;
                    c.mowerAt = ramp;
                    j.stage = MowRoll;
                    j.time = 0.0f;
                }
            }
            break;
        case MowRoll:
        case MowLap:
        case MowBack: {
            // Walking behind the mower, hands on its handle. It goes where it's pushed.
            glm::vec2 to = j.stage == MowRoll ? lapPoint(c, 0) : j.stage == MowLap ? lapPoint(c, j.count + 1) : ramp;
            const glm::vec2 d = to - c.mowerAt;
            const float len = glm::length(d);
            const glm::vec2 dir{std::sin(c.mowerYaw), std::cos(c.mowerYaw)};
            const glm::vec2 handle = c.mowerAt - dir * 1.0f;
            goTo(*p, handle, 1.4f, 0.15f);
            faceTo(*p, c.mowerAt + dir);
            doing(*p, Pedestrian::Action::Carry);
            c.mowing = j.stage == MowLap;
            if (near(*p, handle, 0.5f) && len > 0.05f) {
                const float want = std::atan2(d.x, d.y);
                float turn = want - c.mowerYaw;
                while (turn > kPi)
                    turn -= 2.0f * kPi;
                while (turn < -kPi)
                    turn += 2.0f * kPi;
                c.mowerYaw += std::clamp(turn, -dt * 1.6f, dt * 1.6f);
                if (std::abs(turn) < 0.6f)
                    c.mowerAt += d / len * std::min(len, kMowerSpeed * dt);
            }
            if (len < 0.3f || j.time > 90.0f) {
                j.time = 0.0f;
                if (j.stage == MowRoll) {
                    j.stage = MowLap;
                    j.count = 0;
                } else if (j.stage == MowLap) {
                    if (++j.count >= 4) {
                        c.mowed = 1.0f;
                        j.stage = MowBack;
                    }
                } else {
                    j.stage = MowLoad;
                }
            }
            break;
        }
        case MowLoad:
            // Up the ramp, the gate back up.
            p->orders.hasGoal = false;
            faceTo(*p, flat(a->position));
            doing(*p, Pedestrian::Action::Carry);
            c.mowerAt = onTrailer;
            c.mowerOff = false;
            c.ramp = std::max(0.0f, c.ramp - dt / 2.0f);
            if (c.ramp <= 0.0f)
                j.stage = YardDone;
            break;
        case TrimWalk:
        case TrimEdge: {
            // Edging: along the sidewalk side of the lot, then up the far lot line and back down.
            const glm::vec2 route[4] = {c.lawnA, c.lawnB, 0.5f * (c.lawnB + c.lawnC), c.lawnB};
            const glm::vec2 to = j.stage == TrimWalk ? c.lawnA : route[size_t(std::min(j.count, 3))];
            goTo(*p, to, j.stage == TrimWalk ? 1.4f : 0.55f, 0.35f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None, j.stage == TrimEdge ? motion::Activity::Sweep : motion::Activity::None);
            if (near(*p, to, 0.6f) || j.time > 60.0f) {
                j.time = 0.0f;
                if (j.stage == TrimWalk) {
                    j.stage = TrimEdge;
                    j.count = 1;
                } else if (++j.count > 3) {
                    // Edging done. If the one with the blower's gone (run off, hurt), the
                    // trimmer picks it up and blows the walk too.
                    bool blower = false;
                    for (const Crew::Job& other : c.jobs)
                        blower |= other.stage == BlowWait || other.stage == BlowWalk || other.stage == BlowBack;
                    j.stage = blower ? TrimBack : BlowWait;
                }
            }
            break;
        }
        case BlowWait:
            // Waiting by the truck till the mowing's done.
            goTo(*p, flat(a->position) - f * (a->halfLength + 0.5f) - g.out * 1.5f, 1.2f, 0.6f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if ((c.fall ? c.raked : c.mowed) >= 1.0f) {
                j.stage = BlowWalk;
                j.time = 0.0f;
                j.count = 0;
            }
            break;
        case BlowWalk: {
            // Along the sidewalk in front of the lot and up the front walk, blowing the clippings
            // back onto the grass.
            const glm::vec2 walk = g.kerb(glm::dot(frontMid - g.from, g.drive), 1.2f);
            const glm::vec2 route[3] = {g.kerb(glm::dot(c.lawnA - g.from, g.drive), 1.2f), g.kerb(glm::dot(c.lawnB - g.from, g.drive), 1.2f),
                                        0.5f * (walk + frontMid)};
            const glm::vec2 to = route[size_t(std::min(j.count, 2))];
            goTo(*p, to, 0.7f, 0.4f);
            faceTo(*p, to + g.drive * 0.5f);
            doing(*p, Pedestrian::Action::None, motion::Activity::Sweep);
            if (near(*p, to, 0.6f) || j.time > 45.0f) {
                j.time = 0.0f;
                if (++j.count > 2)
                    j.stage = c.fall && c.bags < c.bagsWanted ? BagUp : BlowBack;
            }
            break;
        }
        case RakeLap:
        case LawnBlow: {
            // Row by row from the back of the lot toward the pile. A rake is slow
            // (long pulls toward you, ~0.35 m/s along the row); a blower walks it.
            const bool rake = j.stage == RakeLap;
            const glm::vec2 to = rowPoint(c, j.count);
            goTo(*p, to, rake ? 0.35f : 0.6f, 0.4f);
            // Both face the street: the leaves go toward the front.
            faceTo(*p, flat(p->position) + glm::normalize(frontMid - 0.5f * (c.lawnC + c.lawnD) + glm::vec2(1e-4f)));
            doing(*p, Pedestrian::Action::None, motion::Activity::Sweep);
            if (near(*p, to, 0.6f) || j.time > 40.0f) {
                j.time = 0.0f;
                if (++j.count >= kLawnRows) {
                    // The last rows go into the pile; the raker then bags it.
                    j.stage = rake ? BagUp : BlowBack;
                    j.count = 0;
                }
            }
            break;
        }
        case BagUp: {
            // Kraft paper lawn bags: fill at the pile, carry to the kerb, stand them in a row.
            // About a minute a bag (hold it open, rake or scoop it in, fold the top).
            const float along = glm::dot(frontMid - g.from, g.drive);
            const glm::vec2 kerbSpot = g.kerb(along + 1.2f + 0.55f * float(c.bags), 0.45f);
            const bool carrying = (j.count % 2) == 1;
            const glm::vec2 to = carrying ? kerbSpot : c.pileAt + glm::vec2(0.6f, 0.0f);
            goTo(*p, to, carrying ? 1.0f : 1.2f, 0.4f);
            p->orders.hasFace = false;
            doing(*p, carrying ? Pedestrian::Action::Carry : Pedestrian::Action::None,
                  carrying ? motion::Activity::None : motion::Activity::Sweep);
            const float fill = carrying ? 0.0f : 40.0f;
            if ((near(*p, to, 0.6f) && j.time > fill) || j.time > fill + 60.0f) {
                j.time = 0.0f;
                if (carrying) {
                    ++c.bags;
                    m_leafBagsDirty = true;
                }
                ++j.count;
                if (c.bags >= c.bagsWanted)
                    j.stage = TrimBack;
            }
            break;
        }
        case TrimBack:
        case BlowBack: {
            const glm::vec2 left{f.y, -f.x};
            const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.6f) - left * (a->halfWidth + 0.5f);
            goTo(*p, door, 1.4f, 0.5f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, door, 0.8f) || j.time > 60.0f)
                j.stage = YardDone;
            break;
        }
        default:
            p->orders.hasGoal = false;
            doing(*p, Pedestrian::Action::None);
            break;
        }
        if (j.stage != YardDone)
            allDone = false;
    }
    if (c.fall) {
        // How far along the lawn is: the rake's rows and the blower's, the rake counting more.
        float rakeRows = 0.0f, blowRows = 0.0f;
        bool raker = false, lawnBlower = false;
        for (const Crew::Job& j : c.jobs) {
            if (j.stage == RakeLap)
                raker = true, rakeRows = float(j.count);
            else if (j.stage == LawnBlow)
                lawnBlower = true, blowRows = float(j.count);
        }
        const float r = raker ? rakeRows / kLawnRows : 1.0f, b = lawnBlower ? blowRows / kLawnRows : 1.0f;
        c.raked = std::max(c.raked, std::min(r, b) * 0.999f + (r >= 1.0f && b >= 1.0f ? 0.001f : 0.0f));
        if (!raker && !lawnBlower)
            c.raked = 1.0f;
        // The bags at the kerb, in the city's list (they stay when the crew drives off).
        if (c.bags > 0) {
            const float along = glm::dot(frontMid - g.from, g.drive);
            auto it = std::find_if(m_leafBags.begin(), m_leafBags.end(), [&](const LeafBags& lb) { return lb.yard == yardId; });
            if (it == m_leafBags.end()) {
                m_leafBags.push_back({});
                it = m_leafBags.end() - 1;
            }
            it->yard = yardId;
            it->at = g.kerb(along + 1.2f, 0.45f);
            it->along = g.drive;
            it->count = c.bags;
            it->day = m_day;
            it->pile = c.raked * (1.0f - float(c.bags) / float(std::max(c.bagsWanted, 1)));
            it->pileAt = c.pileAt;
        }
    }
    if (allDone || c.phaseTime > (c.fall ? 1500.0f : 600.0f)) {
        if (!allDone)
            std::printf("[city] landscapers %u: too long on one yard, packing up\n", c.id);
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        c.mowerOff = false;
        c.ramp = 0.0f;
        m_yardsToday.insert(yardId);
        m_yardClaimed.erase(yardId);
        ++m_yardsDone;
        c.phase = Crew::Phase::Leaving;
    }
}

} // namespace sandbox::city
