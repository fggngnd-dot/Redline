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
    if (s >= BlowWait && s <= BlowBack) {
        if (running)
            *running = s == BlowWalk;
        return 2;
    }
    return 0;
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
        const int stages[3] = {MowRamp, TrimWalk, BlowWait};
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
            if (c.mowed >= 1.0f) {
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
                    j.stage = BlowBack;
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
    if (allDone || c.phaseTime > 600.0f) {
        if (!allDone)
            std::printf("[city] landscapers %u: ten minutes on one yard, packing up\n", c.id);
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
