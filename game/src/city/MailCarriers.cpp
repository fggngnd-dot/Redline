// The U.S. Postal Disservice's letter carriers (city/CityServices.h).
//
// Modelled on a city "park and loop" route: the carrier drives the delivery
// truck to a block, parks at the kerb, walks the loop house to house with the
// satchel on the shoulder (up the front walk, the mail into the box by the
// door, the lid clacks shut), comes back to the truck and drives on to the
// next block. Chicago carriers are on the street from about 10 AM after
// casing the mail at the station, six days a week. In the game each house
// block near the player gets its carrier once a day, Monday to Saturday, at a
// time of its own between 10 AM and 4:15 PM; a block that comes into view more
// than an hour and a half after its time was done while you were away.

#include "CityServices.h"

#include "../Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

constexpr float kMailFrom = 10.0f, kMailLast = 16.25f, kMailLate = 1.5f;

// The carrier's walk.
enum MailStage { ToHouse = 100, Post, ToTruck };

// The houses along one street face of a block: where the carrier stands, where the box is.
void mailStopsOnFace(const World& w, const Face& face, std::vector<glm::vec2>& stand, std::vector<glm::vec2>& door)
{
    stand.clear();
    door.clear();
    const BlockPlan plan = w.planBlock(face.bx, face.bz);
    const FaceGeometry g = faceGeometry(w, face);
    if (!g.street)
        return;
    std::vector<std::pair<float, std::pair<glm::vec2, glm::vec2>>> list;
    for (const Lot& lot : plan.lots) {
        if (lot.place != PlaceId::None || lot.utility || lot.shop != ShopKind::None)
            continue;
        const float gaps[4] = {lot.z0 - plan.z0, plan.z1 - lot.z1, lot.x0 - plan.x0, plan.x1 - lot.x1};
        int side = -1;
        float best = 1e30f;
        for (int k = 0; k < 4; ++k)
            if (gaps[k] < best && faceGeometry(w, {face.bx, face.bz, k}).street) {
                best = gaps[k];
                side = k;
            }
        if (side != face.side || best > w.settings().sidewalkWidth + 4.0f)
            continue;
        const glm::vec2 c{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
        const float along = glm::dot(c - g.from, g.drive);
        if (along < 2.0f || along > g.length() - 2.0f)
            continue;
        // A house stands back in its yard (a box by the front door, up the walk); a two-flat's door
        // is on the sidewalk.
        const float doorIn = lot.house ? best + 1.0f : best;
        const float standIn = lot.house ? best + 0.45f : best - 0.45f;
        list.push_back({along, {g.kerb(along, standIn), g.kerb(along, doorIn)}});
    }
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& e : list) {
        stand.push_back(e.second.first);
        door.push_back(e.second.second);
    }
}

} // namespace

bool CityServices::mailToday(const World& w, int bx, int bz, float* hour) const
{
    if (weekday(m_clock) == 6 || !cityPickup(w, bx, bz))
        return false; // (no letter carriers on Sundays)
    if (hour)
        *hour = kMailFrom + float(hashOf(w.settings().seed, 0x3A11, legacyBlock(bx), legacyBlock(bz), dayIndex(m_clock)) % 26u) * 0.25f;
    return true;
}

void CityServices::mailDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& /*people*/)
{
    if (m_hour < kMailFrom || m_hour > kMailLast + kMailLate || crewsOut(CrewKind::Mail) > 0)
        return;
    const glm::vec2 me = flat(in.player);
    const float r = noticeRange;
    int bestX = 0, bestZ = 0;
    float best = 1e30f;
    for (int bz = w.blockZ(me.y - r); bz <= w.blockZ(me.y + r); ++bz)
        for (int bx = w.blockX(me.x - r); bx <= w.blockX(me.x + r); ++bx) {
            const uint64_t key = blockKey(bx, bz);
            float due = 0.0f;
            if (m_mailDone.count(key) || m_mailClaimed.count(key) || !mailToday(w, bx, bz, &due) || m_hour < due)
                continue;
            if (m_hour > due + kMailLate) {
                m_mailDone.insert(key); // (came while you were away)
                continue;
            }
            const glm::vec2 c = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            const float d = glm::length(c - me);
            if (d < r && d < best) {
                best = d;
                bestX = bx;
                bestZ = bz;
            }
        }
    if (best < 1e29f && !startMail(w, traffic, bestX, bestZ))
        m_mailDone.insert(blockKey(bestX, bestZ)); // (nowhere to park: walked from the next block)
}

bool CityServices::sendMailCarrier(const World& w, TrafficSystem& traffic, PedestrianSystem& /*people*/, glm::vec2 nearTo)
{
    // The nearest house block with a good few houses on it (a block of just a corner house or two
    // is left for the carrier walking by).
    const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
    int bestX = 0, bestZ = 0;
    float best = 1e30f;
    std::vector<glm::vec2> stand, door;
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const int bx = cbx + dx, bz = cbz + dz;
            if (!cityPickup(w, bx, bz) || m_mailClaimed.count(blockKey(bx, bz)))
                continue;
            size_t houses = 0;
            for (int side = 0; side < 4; ++side) {
                mailStopsOnFace(w, {bx, bz, side}, stand, door);
                houses += stand.size();
            }
            if (houses < 2)
                continue;
            const glm::vec2 c = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            const float d = glm::length(c - nearTo);
            if (d < best) {
                best = d;
                bestX = bx;
                bestZ = bz;
            }
        }
    return best < 1e29f && startMail(w, traffic, bestX, bestZ);
}

bool CityServices::startMail(const World& w, TrafficSystem& traffic, int bx, int bz)
{
    if (m_mailModel < 0)
        return false;
    // Park on the side of the block with the most houses (nearest the player if it's a tie) and
    // walk the loop: every house round the block, back to the truck.
    std::vector<glm::vec2> stand, door, allStand, allDoor;
    int parkSide = -1;
    size_t most = 0;
    float nearest = 1e30f;
    for (int side = 0; side < 4; ++side) {
        mailStopsOnFace(w, {bx, bz, side}, stand, door);
        allStand.insert(allStand.end(), stand.begin(), stand.end());
        allDoor.insert(allDoor.end(), door.begin(), door.end());
        if (stand.empty())
            continue;
        const FaceGeometry g = faceGeometry(w, {bx, bz, side});
        const float d = glm::length(0.5f * (g.from + g.to) - flat(m_player));
        if (stand.size() > most || (stand.size() == most && d < nearest)) {
            most = stand.size();
            nearest = d;
            parkSide = side;
        }
    }
    if (parkSide < 0)
        return false;
    Crew& c = newCrew(CrewKind::Mail);
    c.bx = bx;
    c.bz = bz;
    c.face = {bx, bz, parkSide};
    const FaceGeometry g = faceGeometry(w, c.face);
    mailStopsOnFace(w, c.face, stand, door);
    const glm::vec2 park = g.lane(std::clamp(glm::dot(stand.front() - g.from, g.drive) + 4.0f, 6.0f, g.length() - 6.0f));
    // Round the block (by the angle from its middle), starting at the house nearest the truck.
    const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
    std::vector<std::pair<float, size_t>> order;
    const float start = std::atan2(stand.front().x - mid.x, stand.front().y - mid.y);
    for (size_t i = 0; i < allStand.size(); ++i) {
        float ang = std::atan2(allStand[i].x - mid.x, allStand[i].y - mid.y) - start;
        while (ang < -0.01f)
            ang += 6.2831853f;
        order.push_back({ang, i});
    }
    std::sort(order.begin(), order.end());
    for (const auto& o : order) {
        c.mailStops.push_back(allStand[o.second]);
        c.mailDoors.push_back(allDoor[o.second]);
    }
    glm::vec2 away = park - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    TrafficAgent* a = traffic.spawnService(w, m_mailModel, 0, park + glm::normalize(away) * 170.0f, park, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    m_mailClaimed.insert(blockKey(bx, bz));
    std::printf("[city] mail carrier %u on block %d,%d: %zu houses round the block\n", c.id, bx, bz, c.mailStops.size());
    a->orders.speedCap = 12.0f;
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 1.0f;
    traffic.setDestination(w, *a, park, true);
    return true;
}

void CityServices::stepMail(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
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
        c.jobs.clear();
        if (c.phase != Crew::Phase::Leaving)
            m_mailClaimed.erase(blockKey(c.bx, c.bz));
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw), left{f.y, -f.x}; // (+X is a vehicle's left)
    // The carrier's seat is on the right: out on the kerb side.
    const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.4f) - left * (a->halfWidth + 0.45f);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 120.0f && a->speed < 0.5f && !c.mailStops.empty() &&
                             glm::length(flat(a->position) - c.mailStops.front()) < 60.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.mailAt = 0;
        const ResponderLook look = (c.bx + c.bz) & 1 ? ResponderLook::MailCarrierFemale : ResponderLook::MailCarrier;
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(look), glm::vec3(door.x, 0.0f, door.y),
                                                  a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            c.jobs.push_back({});
            c.jobs.back().stage = ToHouse;
        } else {
            c.phase = Crew::Phase::Leaving;
        }
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        // (Scared off for good: the rest of the block's mail waits for tomorrow.)
        m_mailDone.insert(blockKey(c.bx, c.bz));
        c.phase = Crew::Phase::Leaving;
        return;
    }
    Pedestrian* p = people.find(c.people.front());
    Crew::Job& j = c.jobs.front();
    if (!working(p))
        return;
    j.time += dt;
    switch (j.stage) {
    case ToHouse: {
        if (c.mailAt >= c.mailStops.size()) {
            j.stage = ToTruck;
            j.time = 0.0f;
            break;
        }
        const glm::vec2 stand = c.mailStops[c.mailAt];
        // A brisk walk: up the front walks and across the lawns (carriers cut across).
        goTo(*p, stand, 1.55f, 0.3f);
        p->orders.hasFace = false;
        doing(*p, Pedestrian::Action::None);
        if (near(*p, stand, 0.5f) || j.time > 45.0f) {
            if (j.time > 45.0f)
                std::printf("[city] %s %u: couldn't reach a door, skipped it\n", crewName(c.kind), c.id);
            j.stage = Post;
            j.time = 0.0f;
        }
        break;
    }
    case Post: {
        // The mail into the box by the door, the lid shut.
        const glm::vec2 d = c.mailDoors[c.mailAt];
        p->orders.hasGoal = false;
        p->orders.face = glm::vec3(d.x, p->position.y + 1.2f, d.y);
        p->orders.hasFace = true;
        doing(*p, Pedestrian::Action::None, motion::Activity::WashWindow);
        if (j.time > 2.2f) {
            ++m_mailDelivered;
            ++m_mailboxLids;
            ++c.mailAt;
            j.stage = ToHouse;
            j.time = 0.0f;
        }
        break;
    }
    case ToTruck:
        goTo(*p, door, 1.55f, 0.4f);
        p->orders.hasFace = false;
        doing(*p, Pedestrian::Action::None);
        if (near(*p, door, 0.7f) || j.time > 60.0f) {
            // In, and on to the next block.
            people.remove(p->id);
            c.people.clear();
            c.jobs.clear();
            m_mailDone.insert(blockKey(c.bx, c.bz));
            c.phase = Crew::Phase::Leaving;
        }
        break;
    default: break;
    }
}

} // namespace sandbox::city
