// The Dept. of Water Mismanagement (city/CityServices.h).
//
// Modelled on how Chicago's Department of Water Management works a main
// break: a century-old cast-iron main under the street splits, and water
// boils up through the asphalt and spreads over the road (in winter it
// freezes; here it just lies there, deep enough to float a tyre at speed).
// Somebody calls 311, and a crew comes in a utility truck: the lane is coned
// off, one worker finds the valve box at the kerb and shuts the main with a
// long valve key (a T-bar down through the box to the valve), and once the
// water's off the rest dig down to the pipe, bolt a repair clamp over the
// split, backfill the hole and tamp it, and drop a steel road plate over it
// until the paving crew comes. The plate stays.
//
// In the game: now and then (waterBreakEvery) a main breaks in a lane near
// the player; a crew's dispatched after waterAfter seconds. Out of sight
// nothing happens: a break only exists where it can be seen.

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

// [0, 1) from a small state (the breaks' dice).
float unit(uint32_t& s)
{
    s = s * 1664525u + 1013904223u;
    return float(s >> 8) * (1.0f / 16777216.0f);
}

// The crew's jobs (Crew::Job::stage).
enum WaterStage {
    WSetCones = 140, WFlag, WPickUp, WConeBoard, WConeDone,          // the cone setter and flagger
    WToValve = 150, WTurnValve, WToTrench, WDig, WClamp, WBackfill, WTamp, WPlate, WBoard, WDone, // the two on the pipe
};

constexpr float kSheetMax = 13.0f;   // m: how far the water spreads while the main's open
constexpr float kFilmMax = 9.0f;     // mm at the middle (hydroplaning from ~70 km/h, weather/RoadGrip)
constexpr float kDigSeconds = 70.0f; // two workers down to the pipe
constexpr float kClampSeconds = 28.0f;
constexpr float kFillSeconds = 40.0f;
constexpr float kTampSeconds = 20.0f;
constexpr float kPlateSeconds = 12.0f;

} // namespace

// ---- The breaks ------------------------------------------------------------------------------

bool CityServices::breakWaterMain(const World& w, glm::vec2 near)
{
    Face f;
    if (!faceAt(w, near, f, 40.0f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    if (!g.street || g.length() < 40.0f)
        return false;
    WaterBreak b;
    b.id = m_nextBreak++;
    b.face = f;
    b.along = std::clamp(glm::dot(near - g.from, g.drive), 16.0f, g.length() - 16.0f);
    b.at = g.lane(b.along);
    b.yaw = std::atan2(g.drive.x, g.drive.y);
    m_breaks.push_back(b);
    ++m_mainsBroken;
    std::printf("[city] a water main burst at (%.0f %.0f)\n", double(b.at.x), double(b.at.y));
    CityEvent e;
    e.kind = CityEvent::Kind::Message;
    e.position = glm::vec3(b.at.x, 0.0f, b.at.y);
    e.text = "A water main burst: water in the street";
    m_events.push_back(e);
    return true;
}

bool CityServices::waterUnder(glm::vec2 at, float& filmMm) const
{
    filmMm = 0.0f;
    for (const WaterBreak& b : m_breaks) {
        if (b.sheet < 0.5f || b.film <= 0.0f)
            continue;
        const float d = glm::length(b.at - at);
        if (d > b.sheet)
            continue;
        // Deepest in the middle, thinning out to the edge of the sheet.
        filmMm = std::max(filmMm, b.film * std::sqrt(std::max(0.0f, 1.0f - d / b.sheet)));
    }
    return filmMm > 0.3f;
}

void CityServices::stepWaterBreaks(const World& w, float dt)
{
    (void)w;
    for (WaterBreak& b : m_breaks) {
        if (b.done && b.film <= 0.0f)
            continue;
        b.age += dt;
        if (b.shut) {
            // The last of it out of the pipe, then the sheet drains into the sewers.
            b.gush = std::max(0.0f, b.gush - dt / 25.0f);
            b.film = std::max(0.0f, b.film - dt * (kFilmMax / 480.0f));
            if (b.film <= 0.0f)
                b.sheet = 0.0f;
            else
                b.sheet = std::max(2.0f, b.sheet - dt * 0.008f);
        } else {
            // Spreading: fast at first, then the sewers take as much as comes up.
            b.sheet = std::min(kSheetMax, b.sheet + dt * (kSheetMax - b.sheet) * 0.012f + dt * 0.03f);
            b.film = std::min(kFilmMax, b.film + dt * 0.08f);
            b.gush = 1.0f;
        }
    }
    // Plated and dry: keep the plate, drop the rest (the vector stays small).
    while (m_breaks.size() > 24) {
        auto it = std::find_if(m_breaks.begin(), m_breaks.end(), [](const WaterBreak& b) { return b.done && b.film <= 0.0f; });
        if (it == m_breaks.end())
            break;
        m_breaks.erase(it);
    }
}

void CityServices::waterDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    (void)people;
    if (m_waterModel < 0)
        return;
    const glm::vec2 me = flat(in.player);
    // Now and then a main lets go somewhere on the streets round the player.
    if (waterBreakEvery > 0.0f && m_hour >= 5.0f) {
        const float p = dt / waterBreakEvery;
        if (unit(m_waterSeed) < p) {
            bool nearOne = false;
            for (const WaterBreak& b : m_breaks)
                if (!b.done && glm::length(b.at - me) < 400.0f)
                    nearOne = true;
            if (!nearOne) {
                // Somewhere 60-150 m off, on a street.
                const float ang = unit(m_waterSeed) * 6.2831853f, r = 60.0f + unit(m_waterSeed) * 90.0f;
                breakWaterMain(w, me + glm::vec2(std::cos(ang), std::sin(ang)) * r);
            }
        }
    }
    if (crewsOut(CrewKind::Water) > 0)
        return;
    // The oldest break near the player that's gone unattended long enough.
    const WaterBreak* due = nullptr;
    for (const WaterBreak& b : m_breaks)
        if (!b.done && !b.plated && b.age >= waterAfter && glm::length(b.at - me) < crewRange && (!due || b.age > due->age))
            due = &b;
    if (due) {
        const WaterBreak b = *due;
        startWaterCrew(w, traffic, b);
    }
}

bool CityServices::sendWaterCrew(const World& w, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near)
{
    (void)people;
    const WaterBreak* best = nullptr;
    float bestD = 220.0f;
    for (const WaterBreak& b : m_breaks) {
        if (b.done || b.plated)
            continue;
        bool taken = false;
        for (const auto& c : m_crews)
            if (c->kind == CrewKind::Water && c->waterBreak == b.id)
                taken = true;
        const float d = glm::length(b.at - near);
        if (!taken && d < bestD) {
            bestD = d;
            best = &b;
        }
    }
    if (!best) {
        if (!breakWaterMain(w, near))
            return false;
        best = &m_breaks.back();
    }
    const WaterBreak b = *best;
    return startWaterCrew(w, traffic, b);
}

bool CityServices::startWaterCrew(const World& w, TrafficSystem& traffic, const WaterBreak& b)
{
    if (m_waterModel < 0)
        return false;
    const FaceGeometry g = faceGeometry(w, b.face);
    const float truckHalf = 4.35f;
    // The truck stops short of the water, in the lane.
    const float stopAlong = std::max(truckHalf + 1.0f, b.along - 9.0f - truckHalf);
    const glm::vec2 target = g.lane(stopAlong);
    const glm::vec2 from = target - g.drive * 170.0f;
    Crew& c = newCrew(CrewKind::Water);
    TrafficAgent* a = traffic.spawnService(w, m_waterModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.waterBreak = b.id;
    c.holeAt = b.at;
    c.holeRadius = 1.1f;
    c.face = b.face;
    c.along = stopAlong;
    // The valve box: in the sidewalk by the kerb, a few metres short of the break.
    c.valveAt = g.kerb(std::max(4.0f, b.along - 7.0f), 0.9f);
    // The cones: a taper behind the truck from the kerb side out past the lane line, then two
    // past the water.
    const float rear = stopAlong - truckHalf;
    const float laneOut = g.kerbToLane + 1.6f;
    for (int k = 0; k < 4; ++k) {
        const float along = rear - 18.0f + float(k) * 5.0f;
        const float lateral = g.kerbToLane - 1.0f + (laneOut - (g.kerbToLane - 1.0f)) * float(k + 1) / 4.0f;
        c.coneSpots.push_back(g.from + g.drive * std::max(0.5f, along) + g.out * lateral);
    }
    c.coneSpots.push_back(g.from + g.drive * (b.along + 3.5f) + g.out * laneOut);
    c.coneSpots.push_back(g.from + g.drive * (b.along + 5.0f) + g.out * (g.kerbToLane + 0.4f));
    c.flagSpot = g.from + g.drive * std::max(0.5f, rear - 20.0f) + g.out * (laneOut + 0.6f);
    c.flagFace = c.flagSpot - g.drive * 10.0f;
    a->lightsOn = true;
    a->orders.speedCap = 12.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    std::printf("[city] a water crew is on its way to the main break at (%.0f %.0f)\n", double(b.at.x), double(b.at.y));
    return true;
}

// ---- The repair ------------------------------------------------------------------------------

void CityServices::stepWater(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    WaterBreak* b = nullptr;
    for (WaterBreak& x : m_breaks)
        if (x.id == c.waterBreak)
            b = &x;
    auto standDown = [&]() {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
                p->activity = motion::Activity::None;
            }
        c.people.clear();
        c.jobs.clear();
        c.conesOut = 0;
        c.valveKeyOut = false;
    };
    if (!a || !b) {
        standDown();
        c.phase = Crew::Phase::Leaving;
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
        const bool stuck = c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - b->at) < 60.0f;
        if (!a->arrived && !stuck)
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        // Three out of the cab on the kerb side: cones, the valve, the shovel.
        const ResponderLook looks[3] = {ResponderLook::WaterWorker, ResponderLook::WaterWorker2, ResponderLook::WaterWorkerFemale};
        const glm::vec2 f = forwardOf(a->yaw), toKerb = -g.out;
        for (int k = 0; k < 3; ++k) {
            const glm::vec2 at = flat(a->position) + f * (a->halfLength - 1.2f - float(k) * 0.8f) + toKerb * (a->halfWidth + 0.5f);
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[(c.id + uint32_t(k)) % 3]),
                                                      glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = k == 0 ? int(WSetCones) : k == 1 ? int(WToValve) : int(WToTrench);
                c.jobs.push_back(j);
            }
        }
        if (c.people.empty())
            c.phase = Crew::Phase::Leaving;
        return;
    }

    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f || c.people.empty()) {
        std::printf("[city] %s %u: nobody left to finish, the truck leaves (the break waits for another crew)\n", crewName(c.kind), c.id);
        standDown();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 fwd = forwardOf(a->yaw);
    const glm::vec2 door = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    const glm::vec2 kerbSide = b->at - g.out * 1.6f; // beside the hole, toward the kerb
    const glm::vec2 roadSide = b->at + g.out * 1.6f;
    // Someone's on the cones and able to work; the flagger at their post.
    bool coneWorker = false, flagReady = false;
    for (size_t i = 0; i < c.people.size(); ++i) {
        const int st = c.jobs[i].stage;
        const Pedestrian* p = people.find(c.people[i]);
        if ((st == WSetCones || st == WFlag || st == WPickUp) && working(p))
            coneWorker = true;
        if (st == WFlag && working(p) && (glm::length(flat(p->position) - c.flagSpot) < 3.0f || c.jobs[i].time > 30.0f))
            flagReady = true;
    }
    const bool coned = c.conesOut >= int(c.coneSpots.size());
    // How many are digging (the hole goes faster with two).
    int diggers = 0;
    for (size_t i = 0; i < c.people.size(); ++i)
        if (c.jobs[i].stage == WDig && working(people.find(c.people[i])))
            ++diggers;
    bool pipeDone = b->plated;
    bool allAboard = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        if (p && j.stage == WDone && c.conesOut > 0 && !coneWorker) {
            p->hidden = false; // the cones are still out and their partner's gone: out again
            j.stage = WPickUp;
            j.time = 0.0f;
        }
        if (p && (j.stage == WConeDone || j.stage == WDone)) {
            p->hidden = true;
            continue;
        }
        if (!working(p)) {
            allAboard = false;
            continue;
        }
        j.time += dt;
        // The side of the hole this worker digs from (they don't stand in each other's way).
        const glm::vec2 mySide = (i % 2) ? roadSide : kerbSide;
        switch (j.stage) {
        // ---- The cone setter, then flagger ----
        case WSetCones: {
            if (coned) {
                j.stage = WFlag;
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
        case WFlag: {
            goTo(*p, c.flagSpot, 1.5f, 0.4f);
            faceTo(*p, c.flagFace);
            const bool there = near(*p, c.flagSpot, 0.6f) || (j.time > 20.0f && near(*p, c.flagSpot, 3.0f)) || j.time > 30.0f;
            doing(*p, there ? Pedestrian::Action::Work : Pedestrian::Action::None, there ? motion::Activity::DirectTraffic : motion::Activity::None);
            if (pipeDone) {
                j.stage = WPickUp;
                j.time = 0.0f;
            }
            break;
        }
        case WPickUp: {
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            if (c.conesOut <= 0) {
                j.stage = WConeBoard;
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
        case WConeBoard:
            goTo(*p, door, 1.6f, 0.5f);
            if (near(*p, door, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = WConeDone;
            }
            break;
        case WConeDone: p->hidden = true; break;

        // ---- The valve, then the pipe ----
        case WToValve:
            goTo(*p, c.valveAt + g.out * 0.7f, 1.5f, 0.4f);
            faceTo(*p, c.valveAt);
            doing(*p, Pedestrian::Action::None);
            if (near(*p, c.valveAt, 1.2f) || j.time > 45.0f) {
                j.stage = WTurnValve;
                j.time = 0.0f;
            }
            break;
        case WTurnValve:
            // The box lid up, the key down onto the valve nut, and turned, and turned (a 6-inch
            // gate valve is twenty-odd turns).
            p->orders.hasGoal = false;
            faceTo(*p, c.valveAt);
            doing(*p, Pedestrian::Action::Kneel);
            c.valveKeyOut = true;
            if (j.time > 22.0f) {
                c.valveKeyOut = false;
                if (!b->shut) {
                    b->shut = true;
                    ++m_valvesShut;
                    std::printf("[city] %s %u: the main's shut off\n", crewName(c.kind), c.id);
                }
                j.stage = WToTrench;
                j.time = 0.0f;
            }
            break;
        case WToTrench:
            goTo(*p, mySide, 1.4f, 0.5f);
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::None);
            // Nobody digs in the lane until it's coned off and flagged (or the flagger can't get
            // there: not for ever), the water's off, and the worst of it has drained.
            if ((near(*p, mySide, 0.7f) || j.time > 40.0f) && b->shut && b->gush < 0.3f && ((coned && flagReady) || j.time > 70.0f || !coneWorker)) {
                j.stage = WDig;
                j.time = 0.0f;
            }
            break;
        case WDig:
            p->orders.hasGoal = false;
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Rake);
            b->trench = std::min(1.0f, b->trench + dt * float(std::max(diggers, 1)) / (2.0f * kDigSeconds));
            if (b->trench >= 1.0f) {
                j.stage = WClamp;
                j.time = 0.0f;
            }
            break;
        case WClamp:
            // Down in the hole: the split cleaned off, the repair clamp round the pipe, bolted up.
            p->orders.hasGoal = false;
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::Kneel);
            if (j.time > kClampSeconds) {
                b->clamped = true;
                j.stage = WBackfill;
                j.time = 0.0f;
            }
            break;
        case WBackfill:
            p->orders.hasGoal = false;
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Rake);
            if (b->clamped)
                b->fill = std::min(1.0f, b->fill + dt / kFillSeconds);
            if (b->fill >= 1.0f) {
                j.stage = WTamp;
                j.time = 0.0f;
            }
            break;
        case WTamp:
            // The fill tamped down (the tamper's recording plays).
            p->orders.hasGoal = false;
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Sweep);
            if (j.time > kTampSeconds) {
                j.stage = WPlate;
                j.time = 0.0f;
            }
            break;
        case WPlate:
            // The steel plate off the truck and over the hole, between them.
            goTo(*p, mySide, 1.0f, 0.4f);
            faceTo(*p, b->at);
            doing(*p, Pedestrian::Action::Carry);
            if (j.time > kPlateSeconds) {
                if (!b->plated) {
                    b->plated = true;
                    ++m_mainsRepaired;
                    std::printf("[city] %s %u: clamped, backfilled and plated\n", crewName(c.kind), c.id);
                    CityEvent e;
                    e.kind = CityEvent::Kind::Message;
                    e.position = glm::vec3(b->at.x, 0.0f, b->at.y);
                    e.text = "The water main's fixed: a steel plate over it until the paving crew comes";
                    m_events.push_back(e);
                }
                pipeDone = true;
                j.stage = WBoard;
                j.time = 0.0f;
            }
            break;
        case WBoard:
            if (c.conesOut > 0 && !coneWorker) {
                j.stage = WPickUp;
                j.time = 0.0f;
                break;
            }
            doing(*p, Pedestrian::Action::None);
            p->orders.hasFace = false;
            goTo(*p, door, 1.5f, 0.5f);
            if (near(*p, door, 0.7f) || j.time > 40.0f) {
                p->hidden = true;
                j.stage = WDone;
            }
            break;
        case WDone: p->hidden = true; break;
        default: break;
        }
        if (j.stage != WConeDone && j.stage != WDone)
            allAboard = false;
    }
    // The valve worker gone before the valve was shut: whoever's left on the pipe does it.
    if (!b->shut) {
        bool someoneOnValve = false;
        for (size_t i = 0; i < c.people.size(); ++i)
            if ((c.jobs[i].stage == WToValve || c.jobs[i].stage == WTurnValve) && working(people.find(c.people[i])))
                someoneOnValve = true;
        if (!someoneOnValve)
            for (size_t i = 0; i < c.people.size(); ++i)
                if (c.jobs[i].stage == WToTrench && working(people.find(c.people[i]))) {
                    c.jobs[i].stage = WToValve;
                    c.jobs[i].time = 0.0f;
                    break;
                }
    }
    // Everyone's at the pipe but the hole's only half dug and one of them's gone: the other digs on alone (slower). Fine as is.
    if (allAboard) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        b->done = true;
        c.phase = Crew::Phase::Leaving;
        a->hold = false;
    }
    // The lane's closed from the flagger to past the hole while the crew's out.
    if (c.phase == Crew::Phase::Working && !c.people.empty()) {
        WorkZone z;
        const float a0 = std::min(glm::dot(c.coneSpots.front() - g.from, g.drive), glm::dot(c.flagSpot - g.from, g.drive)) - 1.0f;
        const float a1 = glm::dot(b->at + g.drive * 5.0f - g.from, g.drive);
        z.forward = g.drive;
        z.centre = g.lane(0.5f * (a0 + a1));
        z.halfLength = 0.5f * std::max(2.0f, a1 - a0);
        z.halfWidth = 1.6f;
        m_workZones.push_back(z);
    }
}

} // namespace sandbox::city
