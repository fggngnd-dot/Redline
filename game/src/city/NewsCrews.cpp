// TV news crews and the news helicopter (city/CityServices.h).
//
// Modelled on how local TV news covers breaking stories in a big city:
//  - A live truck goes out once a story's worth it: a working fire (a second
//    alarm, or any building on fire), shots fired, a death, an explosion. It
//    parks back from the police tape, a block's length off, where it won't be
//    in the fire department's way.
//  - ENG (electronic news gathering) trucks send pictures back over microwave:
//    a telescoping mast (about 42 ft, 12.8 m, at full height) comes up out of
//    the roof with a dish on a pan-and-tilt head aimed at the station's receive
//    site on top of the tallest tower downtown. Before it goes up the crew looks
//    up: a mast that touches an overhead power line kills people, so under the
//    wires it stays down and the photographer's backpack (bonded cellular)
//    carries the shot instead. Satellite (SNG) trucks fold a 1.8 m dish up off
//    the roof and point it south at the geostationary arc instead.
//  - The crew is a reporter and a photographer ("photog"), or just one doing
//    both. The photographer gets the camera and tripod out of the back, sets up
//    the shot with the scene behind the reporter, and between live shots takes
//    the camera off the sticks to shoot B-roll along the tape. The reporter
//    phones the desk, writes, and does live hits (a minute or so) at the top of
//    each newscast, standing with the lights, the smoke or the tape behind.
//  - People gather behind a live shot to wave or film it on their phones.
//  - The helicopter (an AS350-type, pilot and photographer, a gyro-stabilised
//    camera ball under the nose) flies about 1,000 ft up, above the police
//    helicopter, and circles. For a police chase it finds the police
//    helicopter and stays up out of its way; a city's stations often share one
//    ("pool") helicopter, as here. Police watch the live pictures too.
// The stations are the game's own: Channel 9 Shy Town (on the map), Action 7
// News 7, News 5 and KTV 32.

#include "CityServices.h"

#include "../Island.h"
#include "../Random.h"
#include "../services/Places.h"
#include "../timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u;  // as CityServices.cpp
constexpr uint32_t kOnlookerKey = 0x50000000u;   // pedestrians' pointKey while watching a live shot
constexpr float kPi = 3.14159265f;
constexpr int kMaxTrucks = 2;           // out at once near the player
constexpr size_t kMaxOnlookers = 4;
constexpr float kMastHeight = 12.8f;    // 42 ft, roof to the dish
constexpr float kMastRate = 1.0f / 50.0f; // full height in 50 s
constexpr float kLiveShot = 48.0f;      // seconds on the air
constexpr float kBetweenShots = 80.0f;
// The receive site: the dish on top of Sentinel Tower (MapPlaceData).
constexpr glm::vec2 kReceiveSite{577.0f, 625.0f};

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }
float wrap(float a) { return std::remainder(a, 2.0f * kPi); }

void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.35f)
{
    p.orders.goal = goal;
    p.orders.hasGoal = true;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}

void faceTo(Pedestrian& p, glm::vec2 at)
{
    p.orders.face = glm::vec3(at.x, p.position.y + 0.5f, at.y);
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

// The crew's jobs (Crew::Job::stage).
enum NewsStage {
    // The photographer.
    GearOut = 120, ToSticks, SetSticks, OnSticks, Broll, BackToSticks, Strike, ToTruck,
    // The reporter.
    ToMark = 140, Desk, OnAir, Writing, Board,
};
// The crew as a whole (Crew::slot).
enum NewsStep { SetUp = 0, Covering, PackUp };

bool fireStory(const std::string& s) { return s.find("fire") != std::string::npos; }
bool shotStory(const std::string& s) { return s.find("shot") != std::string::npos || s.find("gun") != std::string::npos; }
bool blastStory(const std::string& s) { return s.find("explosion") != std::string::npos || s.find("blast") != std::string::npos; }

} // namespace

const char* stationName(NewsStation s)
{
    switch (s) {
    case NewsStation::Wgnope9: return "Channel 9 Shy Town";
    case NewsStation::Eyewitless7: return "Action News 7";
    case NewsStation::NBSee5: return "News 5";
    case NewsStation::Faux32: return "KTV 32";
    default: return "the news";
    }
}

const char* stationShort(NewsStation s)
{
    switch (s) {
    case NewsStation::Wgnope9: return "Channel 9";
    case NewsStation::Eyewitless7: return "Action 7";
    case NewsStation::NBSee5: return "News 5";
    case NewsStation::Faux32: return "KTV 32";
    default: return "the news";
    }
}

// ---- The assignment desk ---------------------------------------------------------------------

void CityServices::newsDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    // (Once a second.)
    if (!era::since(w.settings().year, era::kLiveTrucks))
        return; // a man with a notebook, and it's in tomorrow's paper
    const glm::vec2 me = flat(in.player);
    m_wantedFor = in.wantedStars >= 3 ? m_wantedFor + 1.0f : 0.0f;
    m_newsCooldown = std::max(0.0f, m_newsCooldown - 1.0f);
    // The game's stories, and bodies that have lain in the street a while (the medical examiner's list).
    m_leads = in.leads;
    for (const auto& [id, lying] : m_bodyLying)
        if (lying > 90.0f)
            if (const Pedestrian* p = people.find(id); p && p->wounds.dead && !p->hidden) {
                NewsLead l;
                l.id = 0x40000000u | id;
                l.position = p->position;
                l.what = "a body found in the street";
                l.age = lying;
                l.weight = 2;
                m_leads.push_back(l);
            }
    for (const NewsLead& l : m_leads)
        m_newsSeen[l.id] = in.time;
    for (auto it = m_newsSeen.begin(); it != m_newsSeen.end();)
        it = in.time - it->second > 900.0f ? m_newsSeen.erase(it) : std::next(it);

    // The helicopter: a chase at three stars that's gone on a while, or the biggest stories.
    if (m_chopper.phase == NewsChopper::Phase::Away && in.time >= m_chopper.nextAt) {
        if (m_wantedFor >= 45.0f) {
            sendNewsChopper(in.wantedAt, "a police chase", true);
        } else {
            for (const NewsLead& l : m_leads)
                if (l.weight >= 4 && l.age >= 90.0f && glm::length(flat(l.position) - me) < 700.0f) {
                    sendNewsChopper(l.position, l.what, false);
                    break;
                }
        }
    }

    // A live truck for the biggest story near the player that's run long enough. A big one
    // (weight 3 or more) gets a second station's truck too, a little later.
    if (m_newsCooldown > 0.0f || crewsOut(CrewKind::News) >= kMaxTrucks)
        return;
    const NewsLead* best = nullptr;
    for (const NewsLead& l : m_leads) {
        if (l.weight < 2 || glm::length(flat(l.position) - me) > crewRange)
            continue;
        const int trucks = int(m_newsCovered.count(l.id)) + int(m_newsCovered.count(l.id ^ 0x80000000u));
        const float after = newsAfter * (l.weight >= 3 ? 0.6f : 1.0f) * (trucks ? 2.0f : 1.0f);
        if (l.age < after || trucks >= (l.weight >= 3 ? 2 : 1))
            continue;
        // A story within a block of one already being covered is the same story.
        bool covered = false;
        for (const auto& c : m_crews)
            if (c->kind == CrewKind::News && c->lead != l.id && glm::length(flat(c->scene) - flat(l.position)) < 80.0f)
                covered = true;
        if (covered)
            continue;
        if (!best || l.weight > best->weight || (l.weight == best->weight && l.age > best->age))
            best = &l;
    }
    if (!best)
        return;
    const uint32_t key = m_newsCovered.count(best->id) ? best->id ^ 0x80000000u : best->id;
    if (sendNewsVan(w, traffic, people, best->position, best->what, best->id)) {
        m_newsCovered.insert(key);
        m_newsCooldown = 30.0f;
    } else {
        m_newsCooldown = 20.0f; // (no road: try again in a while)
    }
}

bool CityServices::sendNewsVan(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const glm::vec3& scene,
                               const std::string& what, uint32_t lead, int station)
{
    (void)people;
    // A station that hasn't got a truck out already.
    bool out[int(NewsStation::Count)] = {};
    for (const auto& c : m_crews)
        if (c->kind == CrewKind::News)
            out[int(c->station)] = true;
    if (station < 0) {
        Random rng(hashOf(w.settings().seed, 0x7E75, lead, m_nextCrew, int(scene.x), int(scene.z)));
        const int first = int(rng.next() % uint32_t(NewsStation::Count));
        for (int i = 0; i < int(NewsStation::Count) && station < 0; ++i) {
            const int s = (first + i) % int(NewsStation::Count);
            if (!out[s] && m_newsModels[s] >= 0)
                station = s;
        }
    }
    if (station < 0 || station >= int(NewsStation::Count) || m_newsModels[station] < 0)
        return false;
    // Parked back from the scene along the nearest street (out of the fire engines' way):
    // 40 m along the kerb, toward whichever end leaves more room.
    const glm::vec2 at = flat(scene);
    glm::vec2 target = at;
    // The nearest street kerb to the scene (a fire's in a building, off the street: the street
    // in front of it, or round the corner).
    Face f;
    bool found = false;
    float bestD = 1e9f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int side = 0; side < 4; ++side) {
                const Face cand{w.blockX(at.x) + dx, w.blockZ(at.y) + dz, side};
                const FaceGeometry g = faceGeometry(w, cand);
                if (!g.street || g.length() < 16.0f)
                    continue;
                const float along = std::clamp(glm::dot(at - g.from, g.drive), 0.0f, g.length());
                const float d = glm::length(g.kerb(along) - at);
                if (d < bestD) {
                    bestD = d;
                    f = cand;
                    found = true;
                }
            }
    if (found && bestD < 90.0f) {
        const FaceGeometry g = faceGeometry(w, f);
        {
            const float along = glm::dot(at - g.from, g.drive);
            const float ahead = along + 40.0f, behind = along - 40.0f;
            const float pick = (g.length() - ahead) > behind ? ahead : behind;
            target = g.lane(std::clamp(pick, 8.0f, g.length() - 8.0f));
        }
    }
    glm::vec2 away = target - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    const glm::vec2 from = target + glm::normalize(away) * 190.0f;
    Crew& c = newCrew(CrewKind::News);
    TrafficAgent* a = traffic.spawnService(w, m_newsModels[station], 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        std::printf("[city] the %s live truck couldn't get to %s (no road)\n", stationName(NewsStation(station)), what.c_str());
        return false;
    }
    c.agent = a->id;
    c.station = NewsStation(station);
    c.satellite = c.station == NewsStation::Faux32;
    c.lead = lead;
    c.scene = scene;
    c.story = what;
    a->lightsOn = false;
    a->orders.speedCap = 15.0f; // (in a hurry, but no lights or siren)
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 2.0f;
    traffic.setDestination(w, *a, target, true);
    std::printf("[city] the %s live truck is on its way to %s\n", stationName(c.station), what.c_str());
    return true;
}

// ---- What the reporter says --------------------------------------------------------------------

void CityServices::newsSays(const Crew& c, const Pedestrian& reporter, const std::string& text)
{
    m_newsLine.who = std::string(stationShort(c.station)) + " reporter";
    m_newsLine.text = text;
    m_newsLine.at = reporter.position + glm::vec3(0.0f, 1.6f, 0.0f);
    const PedLook& look = pedLooks()[size_t(reporter.look)];
    m_newsLine.voice = look.female ? 2 : 1;
    m_newsLine.serial = ++m_newsSerial;
    std::printf("[city] %s: \"%s\"\n", m_newsLine.who.c_str(), text.c_str());
}

// ---- On the scene ------------------------------------------------------------------------------

void CityServices::stepNews(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
                p->activity = motion::Activity::None;
                p->carry = motion::Prop::None;
            }
        c.people.clear();
        c.jobs.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        c.mast = std::max(0.0f, c.mast - dt * kMastRate * 1.4f);
        if (c.mast > 0.0f) {
            a->hold = true; // (never drive off with the mast up)
            return;
        }
        a->hold = false;
        a->orders.active = false;
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw), left{f.y, -f.x}; // (+X is a vehicle's left; the kerb is -left)
    const glm::vec2 truck = flat(a->position);
    const glm::vec2 rear = truck - f * (a->halfLength + 1.0f) - left * 0.6f;
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        const bool close = glm::length(truck - flat(c.scene)) < 90.0f;
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && close)) {
            if (c.phaseTime > 300.0f) {
                std::printf("[city] %s %u: never got there\n", crewName(c.kind), c.id);
                c.phase = Crew::Phase::Leaving;
            }
            return;
        }
        if (!a->arrived)
            std::printf("[city] %s %u: boxed in short of the scene, they set up here\n", crewName(c.kind), c.id);
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.slot = SetUp;
        c.nextLive = 0.0f;
        // Look up before the mast goes up: wires over the truck (within 5 m to either side of it)?
        const glm::vec2 mastAt = truck - f * (a->halfLength - 2.1f);
        c.overhead = false;
        if (!c.satellite) {
            std::vector<PoleSite> poles;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    polesForBlock(w, w.blockX(mastAt.x) + dx, w.blockZ(mastAt.y) + dz, poles);
            for (const PoleSite& p : poles) {
                const glm::vec2 base = flat(p.base), along = glm::normalize(glm::vec2(p.along.x, p.along.z));
                const glm::vec2 d = mastAt - base;
                const float on = glm::dot(d, along), off = std::abs(d.x * along.y - d.y * along.x);
                if (std::abs(on) < kPoleSpacing * 0.6f && off < 5.0f)
                    c.overhead = true;
            }
        }
        // The dish's aim: the receive site downtown, or the satellite arc (south-southwest, 38 degrees up).
        c.dishYaw = c.satellite ? -0.35f : yawOf(kReceiveSite - mastAt);
        // The shot: on the sidewalk by the truck, the reporter between the camera and the scene.
        glm::vec2 toScene = flat(c.scene) - truck;
        toScene = glm::length(toScene) > 1.0f ? glm::normalize(toScene) : f;
        // Along the kerb toward the scene (the sidewalk's the way to stand, not the road).
        const glm::vec2 along = glm::dot(toScene, f) >= 0.0f ? f : -f;
        const glm::vec2 walk = truck - left * (a->halfWidth + 2.3f);
        c.reporterSpot = walk + along * (a->halfLength + 3.0f);
        c.cameraSpot = c.reporterSpot - along * 3.4f;
        // Out of the cab: the photographer the driver's side, round the front; the reporter the kerb side.
        const ResponderLook reporters[2] = {ResponderLook::Reporter, ResponderLook::ReporterFemale};
        const ResponderLook photogs[2] = {ResponderLook::Photographer, ResponderLook::PhotographerFemale};
        for (int i = 0; i < 2; ++i) {
            const glm::vec2 door = truck + f * (a->halfLength - 1.3f) + left * ((i == 0 ? 1.0f : -1.0f) * (a->halfWidth + 0.5f));
            const ResponderLook look = i == 0 ? photogs[(c.id + uint32_t(c.station)) % 2] : reporters[(c.id / 2 + uint32_t(c.station)) % 2];
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(look),
                                                      glm::vec3(door.x, 0.0f, door.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                c.jobs.push_back({});
                c.jobs.back().stage = i == 0 ? GearOut : ToMark;
            }
        }
        if (c.people.empty())
            c.phase = Crew::Phase::Leaving;
        else
            std::printf("[city] %s %u (%s) on the scene of %s%s\n", crewName(c.kind), c.id, stationName(c.station), c.story.c_str(),
                        c.overhead ? ": wires overhead, no mast, they go live off the backpack" : "");
        return;
    }

    // ---- Working ----
    c.phaseTime += dt;
    WorkZone z; // (traffic goes round it)
    z.centre = truck;
    z.forward = f;
    z.halfLength = a->halfLength + 1.0f;
    z.halfWidth = a->halfWidth + 0.2f;
    m_workZones.push_back(z);
    const size_t onJob = tendCrew(c, people, truck);
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 60.0f) {
        if (c.slot != PackUp)
            std::printf("[city] %s %u: the crew's gone, the truck packs up\n", crewName(c.kind), c.id);
        c.slot = PackUp;
    }
    // Is the story still going? (Off the scanner a while: they wrap up after the next shot.)
    bool going = c.lead == 0;
    for (const NewsLead& l : m_leads)
        going = going || l.id == c.lead;
    if (!going && c.storyOver < 0.0f)
        c.storyOver = c.phaseTime;

    // The mast (or dish) up once the truck's set (stabilisers down, the generator on), unless there are wires.
    const bool upAllowed = c.slot != PackUp && !c.overhead && c.phaseTime > 10.0f;
    if (upAllowed && c.mast <= 0.0f) {
        ++m_mastsRaised;
        std::printf("[city] %s %u: %s going up\n", crewName(c.kind), c.id, c.satellite ? "the dish" : "the mast");
    }
    if (upAllowed)
        c.mast = std::min(1.0f, c.mast + dt * (c.satellite ? kMastRate * 0.8f : kMastRate));
    else if (c.slot == PackUp || c.overhead)
        c.mast = std::max(0.0f, c.mast - dt * kMastRate * 1.4f);
    c.dishTilt = c.satellite ? std::min(c.mast, 1.0f) * 0.66f : 0.0f; // 38 degrees up when it's set

    Pedestrian* photog = nullptr;
    Pedestrian* reporter = nullptr;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        if (!working(p))
            continue;
        if (c.jobs[i].stage >= ToMark)
            reporter = p;
        else
            photog = p;
    }
    // One left: they do both (a one-person crew, "MMJ").
    const bool linked = c.overhead || c.mast >= 1.0f;
    const bool cameraUp = c.tripod && photog && c.jobs.size() > 0;
    const glm::vec2 toReporter = glm::normalize(c.reporterSpot - c.cameraSpot);

    // ---- Live shots ----
    if (c.slot != PackUp) {
        c.nextLive -= dt;
        const bool ready = cameraUp && linked && reporter && near(*reporter, c.reporterSpot, 0.8f);
        // Something on the mark (a crash shoved the truck up the kerb, a wreck came to rest there)? They
        // can see it's no good: further along the sidewalk, one way then the other, clear of the truck.
        const bool keptOff = c.liveTime < 0.0f && c.nextLive <= 0.0f && cameraUp && linked && reporter && !ready &&
                             near(*reporter, c.reporterSpot, 12.0f);
        c.markBlocked = keptOff ? c.markBlocked + dt : 0.0f;
        if (c.markBlocked > 20.0f) {
            c.markBlocked = 0.0f;
            glm::vec2 by{0.0f};
            const float clear = a->halfLength + 1.5f;
            auto clearOf = [&](glm::vec2 d) {
                return glm::length(c.reporterSpot + d - truck) > clear && glm::length(c.cameraSpot + d - truck) > clear;
            };
            // First along the sidewalk on the reporter's own side of the truck, far enough that the camera
            // clears it too: a new mark past the truck means walking round it through the traffic, and a
            // truck shoved up the kerb fills the sidewalk, so they'd never get there.
            const glm::vec2 way = toReporter * (glm::dot(flat(reporter->position) - truck, toReporter) >= 0.0f ? 1.0f : -1.0f);
            bool found = false;
            for (int k = 2; k <= 7 && !found; ++k) {
                const glm::vec2 d = way * (3.5f * float(k)); // (7 m, 10.5 m, 14 m...)
                if (clearOf(d) && glm::dot(c.reporterSpot + d - truck, way) > 0.0f && glm::dot(c.cameraSpot + d - truck, way) > 0.0f) {
                    by = d;
                    found = true;
                    ++c.markMoves;
                }
            }
            for (int tries = 0; tries < 4 && !found; ++tries) {
                ++c.markMoves; // (else 7 m on, 7 m back from where they first stood, 14 m on...)
                by = toReporter * (7.0f * float(c.markMoves) * (c.markMoves % 2 ? 1.0f : -1.0f));
                found = clearOf(by);
            }
            c.reporterSpot += by;
            c.cameraSpot += by;
            c.tripod = false;
            for (size_t i = 0; i < c.people.size(); ++i)
                if (Pedestrian* p = people.find(c.people[i]); working(p)) {
                    const bool talks = c.jobs[i].stage >= ToMark;
                    c.jobs[i].stage = talks ? ToMark : BackToSticks;
                    c.jobs[i].time = 0.0f;
                    if (!talks)
                        p->carry = motion::Prop::NewsCamera;
                }
            std::printf("[city] %s %u: something's on their mark, they set up further along\n", crewName(c.kind), c.id);
        } else if (c.liveTime < 0.0f && ready && c.nextLive <= 0.0f) {
            c.liveTime = 0.0f;
            c.markMoves = 0;
            ++c.liveShots;
            ++m_liveShots;
            if (c.liveShots == 1) {
                NewsStory s;
                s.station = c.station;
                s.headline = std::string("Live: ") + c.story + " in " + services::radioPlace(w, c.scene);
                s.clock = m_clock;
                s.at = c.scene;
                m_newsStories.push_back(s);
                if (m_newsStories.size() > 40)
                    m_newsStories.erase(m_newsStories.begin());
            }
            c.nextCustomer = 0.0f; // (the onlookers come now)
            std::printf("[city] %s %u: live shot %d on %s\n", crewName(c.kind), c.id, c.liveShots, stationName(c.station));
        }
        if (c.liveTime >= 0.0f) {
            const float before = c.liveTime;
            c.liveTime += dt;
            if (reporter) {
                const std::string place = services::radioPlace(w, c.scene);
                const float hour = m_hour;
                auto at = [&](float t) { return before < t && c.liveTime >= t; };
                if (at(0.5f)) {
                    const char* hello = hour < 11.0f ? "Good morning." : hour < 17.0f ? "Good afternoon." : "Good evening.";
                    newsSays(c, *reporter, c.liveShots == 1 ? std::string(hello) + " I'm live in " + place + ", where " + c.story +
                                                                  (fireStory(c.story) ? " has fire crews here in force."
                                                                                      : " has police here in force.")
                                                            : std::string("We're still here in ") + place + ", and the scene behind me is still very active.");
                } else if (at(16.0f)) {
                    newsSays(c, *reporter,
                             fireStory(c.story) ? "You can see the smoke behind me. Firefighters have been pouring water on it, and the street is closed."
                             : shotStory(c.story) ? "Police have this whole block taped off. They haven't said whether anyone is in custody."
                             : blastStory(c.story) ? "People here tell us they felt that blast blocks away. Investigators are only now getting in."
                             : c.story.find("body") != std::string::npos || c.story.find("dead") != std::string::npos
                                 ? "The medical examiner's office has been called. Police are asking anyone who saw anything to come forward."
                                 : "Police are asking people to stay away from the area while they work.");
                } else if (at(34.0f)) {
                    newsSays(c, *reporter, std::string("We'll stay on this one. Reporting live from ") + place + ", for " +
                                               stationName(c.station) + ", back to you.");
                }
            }
            // You, walking into the shot: behind or beside the reporter, in the camera's view.
            if (!c.playerOnAir && in.onFoot) {
                const glm::vec2 me = flat(in.player);
                const glm::vec2 rel = me - c.cameraSpot;
                const float dist = glm::length(rel);
                if (dist > 1.5f && dist < 22.0f && glm::dot(rel / dist, toReporter) > 0.9f) {
                    c.playerOnAir = true;
                    ++m_playerOnAir;
                    CityEvent e;
                    e.kind = CityEvent::Kind::OnTheNews;
                    e.position = in.player;
                    e.text = stationName(c.station);
                    m_events.push_back(e);
                    if (!m_newsStories.empty())
                        m_newsStories.back().player = true;
                    if (in.wantedStars > 0) {
                        CityEvent g;
                        g.kind = CityEvent::Kind::Footage;
                        g.position = in.player;
                        g.text = stationName(c.station);
                        m_events.push_back(g);
                    }
                    std::printf("[city] the player walked into %s's live shot\n", stationName(c.station));
                }
            }
            if (c.liveTime > kLiveShot || !reporter) {
                c.liveTime = -1.0f;
                c.playerOnAir = false;
                c.nextLive = kBetweenShots;
                if (c.liveShots >= 3 || (c.storyOver >= 0.0f && c.liveShots >= 1))
                    c.slot = PackUp;
                else
                    c.slot = Covering;
            }
        }
        if (c.phaseTime > 720.0f || (c.storyOver >= 0.0f && c.phaseTime - c.storyOver > 150.0f)) {
            c.slot = PackUp; // (an hour on scene, or the story's long gone: the desk calls them back)
            c.liveTime = -1.0f;
        }
    }
    const bool live = c.liveTime >= 0.0f;
    const bool soon = c.nextLive < 18.0f;

    // ---- Each of them ----
    bool allIn = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = people.find(c.people[i]);
        if (!working(p)) {
            if (p && p->hidden)
                continue;
            allIn = false;
            continue;
        }
        Crew::Job& j = c.jobs[i];
        j.time += dt;
        auto next = [&](int stage) {
            j.stage = stage;
            j.time = 0.0f;
        };
        if (c.slot == PackUp && j.stage != ToTruck && j.stage != Board && j.stage != Strike) {
            next(j.stage >= ToMark ? Board : (c.tripod ? Strike : ToTruck));
            c.liveTime = -1.0f;
        }
        switch (j.stage) {
        // The photographer.
        case GearOut:
            // The back doors open, the camera, the sticks and the light out.
            goTo(*p, rear, 1.6f, 0.4f);
            if (near(*p, rear, 0.7f)) {
                faceTo(*p, truck);
                doing(*p, Pedestrian::Action::Work);
                if (j.time > 6.0f) {
                    p->carry = motion::Prop::NewsCamera;
                    next(ToSticks);
                }
            } else if (j.time > 40.0f) {
                p->carry = motion::Prop::NewsCamera;
                next(ToSticks);
            }
            break;
        case ToSticks:
        case BackToSticks:
            doing(*p, Pedestrian::Action::None);
            goTo(*p, c.cameraSpot, 1.5f, 0.3f);
            if (near(*p, c.cameraSpot, 0.5f) || j.time > 45.0f)
                next(SetSticks);
            break;
        case SetSticks:
            // Legs out, the camera on the head, levelled, white-balanced, framed up.
            faceTo(*p, c.reporterSpot);
            doing(*p, Pedestrian::Action::Work);
            if (j.time > 5.0f) {
                c.tripod = true;
                p->carry = motion::Prop::None;
                next(OnSticks);
            }
            break;
        case OnSticks:
            // Behind the camera: framing the reporter, watching the scene between shots.
            goTo(*p, c.cameraSpot - toReporter * 0.55f, 1.2f, 0.2f);
            faceTo(*p, live ? c.reporterSpot : flat(c.scene));
            doing(*p, Pedestrian::Action::Work, motion::Activity::Wait);
            if (!live && !soon && c.slot == Covering && j.time > 8.0f) {
                // Off the sticks for B-roll along the tape.
                c.tripod = false;
                p->carry = motion::Prop::NewsCamera;
                next(Broll);
                c.brollAt = int((c.id + uint32_t(c.liveShots)) % 3u);
            }
            break;
        case Broll: {
            // Three spots along the near side of the scene, 18-25 m out, shooting toward it.
            glm::vec2 out = c.cameraSpot - flat(c.scene);
            out = glm::length(out) > 1.0f ? glm::normalize(out) : -toReporter;
            const glm::vec2 side{out.y, -out.x};
            const float sideways = (float(c.brollAt % 3) - 1.0f) * 9.0f;
            const glm::vec2 spot = flat(c.scene) + out * 20.0f + side * sideways;
            if (!near(*p, spot, 0.8f) && j.time < 40.0f) {
                doing(*p, Pedestrian::Action::None);
                goTo(*p, spot, 1.4f, 0.4f);
                j.held = 0.0f;
            } else {
                p->orders.hasGoal = false;
                faceTo(*p, flat(c.scene));
                doing(*p, Pedestrian::Action::Work, motion::Activity::ShootVideo);
                j.held += dt;
                if (j.held > 14.0f) {
                    ++c.brollAt;
                    j.time = 0.0f;
                    j.held = 0.0f;
                }
            }
            if (soon) {
                next(BackToSticks);
                doing(*p, Pedestrian::Action::None);
            }
            break;
        }
        case Strike:
            // The camera off, the legs folded.
            goTo(*p, c.cameraSpot, 1.4f, 0.4f);
            if (near(*p, c.cameraSpot, 0.7f) || j.time > 40.0f) {
                faceTo(*p, c.cameraSpot + toReporter);
                doing(*p, Pedestrian::Action::Work);
                if (j.time > 4.0f || !near(*p, c.cameraSpot, 0.7f)) {
                    c.tripod = false;
                    p->carry = motion::Prop::NewsCamera;
                    next(ToTruck);
                }
            }
            break;
        case ToTruck:
        case Board: {
            doing(*p, Pedestrian::Action::None);
            const glm::vec2 door = j.stage == ToTruck ? rear : truck + f * (a->halfLength - 1.3f) - left * (a->halfWidth + 0.5f);
            goTo(*p, door, 1.5f, 0.4f);
            p->orders.hasFace = false;
            if (near(*p, door, 0.8f) || j.time > 50.0f) {
                p->hidden = true;
                p->carry = motion::Prop::None;
            } else {
                allIn = false;
            }
            break;
        }
        // The reporter.
        case ToMark:
            doing(*p, Pedestrian::Action::None);
            goTo(*p, c.reporterSpot, 1.4f, 0.3f);
            if (near(*p, c.reporterSpot, 0.5f) || j.time > 45.0f)
                next(Desk);
            break;
        case Desk:
        case Writing:
            // On the phone to the assignment desk, then writing on their phone, near the mark.
            if (!near(*p, c.reporterSpot, 3.0f))
                goTo(*p, c.reporterSpot, 1.3f, 0.4f);
            else
                p->orders.hasGoal = false;
            faceTo(*p, flat(c.scene));
            doing(*p, Pedestrian::Action::Work, j.stage == Desk ? motion::Activity::PhoneCall : motion::Activity::PhoneText);
            if (live || (cameraUp && linked && c.nextLive <= 0.0f)) {
                next(OnAir);
            } else if (j.time > 30.0f) {
                next(j.stage == Desk ? Writing : Desk);
            }
            break;
        case OnAir:
            // On the mark, mic up, talking to the lens, the scene over their shoulder.
            goTo(*p, c.reporterSpot, 1.2f, 0.2f);
            faceTo(*p, c.cameraSpot);
            doing(*p, Pedestrian::Action::Work, motion::Activity::ReportLive);
            if (!live && j.time > 3.0f)
                next(Writing);
            break;
        default: break;
        }
    }
    if (c.slot == PackUp && allIn && c.mast <= 0.0f) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        c.tripod = false;
        c.phase = Crew::Phase::Leaving;
        std::printf("[city] %s %u (%s) cleared, %d live shots\n", crewName(c.kind), c.id, stationName(c.station), c.liveShots);
    }
}

// ---- People gathering behind the shot ---------------------------------------------------------

void CityServices::newsOnlookers(const World& w, Crew& c, PedestrianSystem& people, float dt)
{
    (void)w;
    const bool live = c.liveTime >= 0.0f;
    const glm::vec2 toReporter = glm::length(c.reporterSpot - c.cameraSpot) > 0.1f ? glm::normalize(c.reporterSpot - c.cameraSpot)
                                                                                   : glm::vec2(0.0f, 1.0f);
    const glm::vec2 side{toReporter.y, -toReporter.x};
    auto spotFor = [&](size_t i) {
        // Behind the reporter's shoulders, staggered.
        const float across = (i % 2 ? 1.0f : -1.0f) * (1.1f + 0.7f * float(i / 2));
        return c.reporterSpot + toReporter * (2.4f + 0.8f * float(i % 3)) + side * across;
    };
    auto release = [&](Pedestrian* p) {
        if (!p)
            return;
        if ((p->pointKey & 0xF0000000u) == kOnlookerKey) {
            p->pointKey = 0;
            p->toPoint = false;
            if (p->state == Pedestrian::State::Idle)
                p->activityFor = 0.01f;
        }
    };
    // Gone, scared off, or the crew's packing up: on their way.
    for (size_t i = 0; i < c.queue.size();) {
        Pedestrian* p = people.find(c.queue[i]);
        c.queueTime[i] += dt;
        const bool watching = p && (p->pointKey & 0xF0000000u) == kOnlookerKey &&
                              (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle);
        if (!watching || c.slot == PackUp || c.phase != Crew::Phase::Working || (p->toPoint && c.queueTime[i] > 40.0f)) {
            release(p);
            c.queue.erase(c.queue.begin() + std::ptrdiff_t(i));
            c.queueTime.erase(c.queueTime.begin() + std::ptrdiff_t(i));
            continue;
        }
        // Waving at the camera while it's live, filming it on their phones otherwise.
        if (p->state == Pedestrian::State::Idle && !p->toPoint) {
            const motion::Activity want = live && (p->id % 3u) != 0 ? motion::Activity::Wave : motion::Activity::PhoneText;
            if (p->activity != want) {
                p->activity = want;
                p->activityTime = 0.0f;
                p->activityBlend = 0.0f;
            }
            p->activityFor = std::max(p->activityFor, 5.0f);
        }
        ++i;
    }
    if (c.phase != Crew::Phase::Working || c.slot == PackUp || c.liveShots == 0 || c.queue.size() >= kMaxOnlookers)
        return;
    c.nextCustomer -= dt;
    if (c.nextCustomer > 0.0f)
        return;
    Random rng(hashOf(uint64_t(c.id), uint64_t(c.queue.size()), uint64_t(m_clock * 360.0), 0x0B5E));
    c.nextCustomer = rng.range(3.0f, 9.0f);
    Pedestrian* best = nullptr;
    float bestD = 35.0f;
    for (const auto& pp : people.people()) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Civilian || p.state != Pedestrian::State::Walking || p.unit || p.keep || p.pointKey ||
            p.follow || p.dog || p.jogger || p.scene || p.hidden || p.stationed || p.fear > 0.3f || p.injury > 0.1f || p.inFight)
            continue;
        const float d = glm::length(flat(p.position) - c.reporterSpot);
        if (d >= bestD)
            continue;
        bool already = false;
        for (uint32_t id : c.queue)
            already = already || id == p.id;
        if (!already) {
            best = &p;
            bestD = d;
        }
    }
    if (!best || !rng.chance(0.7f))
        return;
    Pedestrian& p = *best;
    const size_t slot = c.queue.size();
    p.state = Pedestrian::State::Walking;
    p.stateTime = 0.0f;
    p.toPoint = true;
    p.pointKey = kOnlookerKey | ((c.id & 0xFFFFu) << 8) | uint32_t(p.id & 0xFFu);
    p.pointAt = spotFor(slot);
    p.pointYaw = yawOf(c.cameraSpot - p.pointAt);
    p.pointSeat = -1.0f;
    p.pointStay = 120.0f;
    p.pointAct = motion::Activity::PhoneText;
    c.queue.push_back(p.id);
    c.queueTime.push_back(0.0f);
    ++m_onlookers;
}

// ---- The helicopter ------------------------------------------------------------------------------

void CityServices::sendNewsChopper(const glm::vec3& story, const std::string& what, bool chase, int station)
{
    if (m_world && !era::since(m_world->settings().year, era::kLiveTrucks))
        return;
    NewsChopper& h = m_chopper;
    if (station < 0)
        station = int(hashOf(uint64_t(h.sorties), uint64_t(story.x), 0xC0C7) % uint32_t(NewsStation::Count));
    h.station = NewsStation(station % int(NewsStation::Count));
    h.story = story;
    h.what = what;
    h.chase = chase;
    h.fuel = NewsChopper::kFuel;
    h.onStation = 0.0f;
    h.live = false;
    h.seesPlayer = false;
    // In from the direction of the airport it's based at (the southwest), 1.6 km out.
    glm::vec2 from = flat(story) + glm::vec2(-0.6f, 0.8f) * 1600.0f;
    if (h.phase != NewsChopper::Phase::Away)
        from = flat(h.position); // (already up: it just turns)
    const float ground = m_world ? m_world->groundHeight(from) : 0.0f;
    if (h.phase == NewsChopper::Phase::Away) {
        h.position = h.previousPosition = {from.x, ground + NewsChopper::kHeight + 60.0f, from.y};
        h.velocity = glm::vec3(0.0f);
        const glm::vec2 d = flat(story) - from;
        h.yaw = h.previousYaw = yawOf(d);
        h.aim = h.previousAim = story;
        ++h.sorties;
    }
    h.phase = NewsChopper::Phase::Inbound;
    std::printf("[city] the %s helicopter is up for %s\n", stationName(h.station), what.c_str());
}

void CityServices::stepNewsChopper(const World& w, const CityInput& in, float dt)
{
    using P = NewsChopper::Phase;
    NewsChopper& h = m_chopper;
    h.previousPosition = h.position;
    h.previousYaw = h.yaw;
    h.previousAim = h.aim;
    m_chopperDebris.step(dt, in.time, [&](float x, float z) { return std::max(w.groundHeight({x, z}), kWaterLevel); });
    if (h.phase == P::Away) {
        h.live = h.seesPlayer = false;
        return;
    }
    // Shot down: it falls (onto the ground: roofs this far up aren't solid), then burns where it came down.
    if (!h.hurt.flying()) {
        if (h.live || h.seesPlayer)
            std::printf("[city] the %s helicopter is going down: the pictures cut out\n", stationName(h.station));
        h.live = h.seesPlayer = false;
        if (h.hurt.down) {
            const float ground = w.groundHeight(flat(h.position));
            float rotor = 1.0f;
            heli::stepDown(h.hurt, h.position, h.velocity, h.yaw, h.pitch, h.roll, rotor, std::max(ground, kWaterLevel),
                           ground < kWaterLevel - 0.3f, dt, in.time, m_chopperDebris);
        } else if (h.hurt.inWater) {
            h.position.y = std::max(h.position.y - 0.4f * dt, kWaterLevel - 3.5f);
        }
        if (h.hurt.boom) {
            h.hurt.boom = false;
            m_chopperBooms.push_back(h.position);
        }
        if (h.hurt.wrecked && in.time - h.hurt.wreckedAt > 300.0f) {
            h.hurt = heli::Hurt();
            h.phase = P::Away;
            h.pitch = h.roll = 0.0f;
            h.velocity = glm::vec3(0.0f);
            h.nextAt = in.time + 900.0f; // the stations lease another
        }
        return;
    }
    const glm::vec2 me = flat(in.player);
    // What it's on: a chase follows where the police think you are (and the pictures, you).
    if (h.chase && in.wantedStars > 0)
        h.story = glm::mix(h.story, in.wantedAt, std::min(1.0f, dt * 0.5f));
    h.seesPlayer = h.phase == P::Orbit && h.chase && in.wantedStars > 0 && glm::length(me - flat(h.story)) < 260.0f;
    const glm::vec3 look = h.seesPlayer ? in.player : h.story;
    h.aim += (look - h.aim) * std::min(1.0f, dt * 1.5f);

    switch (h.phase) {
    case P::Inbound:
        if (glm::length(flat(h.position) - flat(h.story)) < NewsChopper::kRadius + 80.0f) {
            h.phase = P::Orbit;
            h.onStation = 0.0f;
            h.live = true;
            h.orbit = std::atan2(h.position.z - h.story.z, h.position.x - h.story.x);
            NewsStory s;
            s.station = h.station;
            s.headline = std::string("Live from the ") + stationShort(h.station) + " helicopter: " + h.what + " over " +
                         services::radioPlace(w, h.story);
            s.clock = m_clock;
            s.at = h.story;
            s.player = h.chase;
            m_newsStories.push_back(s);
            if (m_newsStories.size() > 40)
                m_newsStories.erase(m_newsStories.begin());
            std::printf("[city] the %s helicopter is live over %s\n", stationName(h.station), h.what.c_str());
        }
        break;
    case P::Orbit: {
        h.onStation += dt;
        h.fuel -= dt;
        bool over = h.fuel <= 0.0f;
        if (h.chase) {
            m_chopperQuiet = in.wantedStars > 0 ? 0.0f : m_chopperQuiet + dt;
            over = over || m_chopperQuiet > 30.0f;
        } else {
            bool going = false;
            for (const NewsLead& l : m_leads)
                going = going || glm::length(flat(l.position) - flat(h.story)) < 60.0f;
            over = over || (!going && h.onStation > (h.what == "a developing story" ? 240.0f : 60.0f)) || h.onStation > 600.0f;
        }
        over = over || glm::length(me - flat(h.story)) > 2500.0f;
        // The police watch the live pictures: while they've lost you and the camera's on you,
        // every so often they get where you are from it.
        if (h.seesPlayer && !in.policeSeeYou && in.time - h.footageSaidAt > 40.0f) {
            h.footageSaidAt = in.time;
            CityEvent e;
            e.kind = CityEvent::Kind::Footage;
            e.position = in.player;
            e.text = stationName(h.station);
            m_events.push_back(e);
            std::printf("[city] the %s helicopter's live pictures show the player\n", stationName(h.station));
        }
        if (h.seesPlayer && !h.saidOnAir) {
            h.saidOnAir = true;
            CityEvent e;
            e.kind = CityEvent::Kind::OnTheNews;
            e.position = in.player;
            e.text = std::string(stationName(h.station)) + "'s helicopter";
            m_events.push_back(e);
            ++m_playerOnAir;
        }
        if (over) {
            h.phase = P::Outbound;
            h.live = false;
            std::printf("[city] the %s helicopter is heading back\n", stationName(h.station));
        }
        break;
    }
    case P::Outbound:
        if (glm::length(flat(h.position) - me) > 2200.0f) {
            h.phase = P::Away;
            h.live = h.seesPlayer = h.saidOnAir = false;
            h.nextAt = in.time + 300.0f;
            return;
        }
        break;
    default: break;
    }

    // ---- Flying: steer for the next point, keep well up, nose the way it goes ----
    glm::vec2 goal = flat(h.story);
    float fastest = 55.0f; // about 110 knots
    if (h.phase == P::Orbit) {
        // A slow, wide circle (about 20 m/s), the camera looking in across it.
        h.orbit += 20.0f / NewsChopper::kRadius * dt;
        goal = flat(h.story) + glm::vec2(std::cos(h.orbit), std::sin(h.orbit)) * NewsChopper::kRadius;
        fastest = 35.0f;
    } else if (h.phase == P::Outbound) {
        goal = flat(h.position) + glm::vec2(-0.6f, 0.8f) * 500.0f;
    }
    const glm::vec2 off = goal - flat(h.position);
    glm::vec2 want = off * (h.phase == P::Orbit ? 0.9f : 0.4f);
    if (h.phase == P::Orbit)
        want += glm::vec2(-std::sin(h.orbit), std::cos(h.orbit)) * 20.0f;
    if (const float s = glm::length(want); s > fastest)
        want *= fastest / s;
    glm::vec2 change = want - glm::vec2(h.velocity.x, h.velocity.z);
    const float most = 5.0f * dt;
    if (const float s = glm::length(change); s > most)
        change *= most / s;
    h.velocity.x += change.x;
    h.velocity.z += change.y;
    const float ground = w.groundHeight(flat(h.position));
    const float top = ground + 25.0f + 230.0f * w.density(flat(h.position)); // over the towers
    const float wantY = std::max(ground + NewsChopper::kHeight, top + 80.0f);
    h.velocity.y += std::clamp(std::clamp((wantY - h.position.y) * 0.5f, -5.0f, 8.0f) - h.velocity.y, -4.0f * dt, 4.0f * dt);
    h.position += h.velocity * dt;
    const glm::vec2 v{h.velocity.x, h.velocity.z};
    if (h.phase == P::Orbit) {
        // On station the pilot keeps the camera side (the left: the photographer's seat) toward the story.
        const glm::vec2 to = flat(h.story) - flat(h.position);
        const float want = wrap(yawOf(to) - kPi * 0.5f);
        h.yaw = wrap(h.yaw + std::clamp(wrap(want - h.yaw) * 0.8f, -0.5f, 0.5f) * dt);
    } else if (glm::length(v) > 3.0f) {
        h.yaw = wrap(h.yaw + std::clamp(wrap(yawOf(v) - h.yaw) * 1.4f, -0.9f, 0.9f) * dt);
    }
    const glm::vec2 fw = forwardOf(h.yaw), push = change / std::max(dt, 1e-4f);
    const glm::vec2 rightV{-fw.y, fw.x};
    const float pitch = std::clamp(glm::dot(push, fw) * 0.04f + glm::dot(v, fw) * 0.003f, -0.22f, 0.25f);
    const float roll = std::clamp(glm::dot(push, rightV) * 0.05f, -0.35f, 0.35f);
    const float ease = 1.0f - std::exp(-2.0f * dt);
    h.pitch += (pitch - h.pitch) * ease;
    h.roll += (roll - h.roll) * ease;
}

void CityServices::newsChopperBulletHit(const glm::vec3& muzzle, const glm::vec3& end, float damage, float time)
{
    NewsChopper& h = m_chopper;
    if (h.phase == NewsChopper::Phase::Away)
        return;
    heli::bulletHit(h.hurt, h.position, heli::frame(h.yaw, h.pitch, h.roll), h.velocity, 1.0f, muzzle, end, damage, time, m_chopperDebris,
                    ++m_chopperHits);
}

void CityServices::newsChopperBlast(const glm::vec3& centre, float radius, float strength, float time)
{
    NewsChopper& h = m_chopper;
    if (h.phase == NewsChopper::Phase::Away)
        return;
    heli::blast(h.hurt, h.position, heli::frame(h.yaw, h.pitch, h.roll), h.velocity, 1.0f, centre, radius, strength, time, m_chopperDebris,
                ++m_chopperHits);
}

} // namespace sandbox::city
