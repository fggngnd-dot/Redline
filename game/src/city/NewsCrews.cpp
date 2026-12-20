// KSHY-7 Eyewitless News (city/CityServices.h).
//
// Modelled on how a local TV station covers breaking news: the assignment
// desk hears a working fire or a shooting on the scanner, and a live truck
// (a box van with a telescoping microwave mast and a dish on the roof)
// heads out with a reporter and a photographer. They park back from the
// scene, the mast goes up for the signal, the photographer sets the camera
// on its sticks on the sidewalk with the scene behind the reporter, and the
// reporter does a live hit: who they are, where they are, what happened,
// what the police or the fire department are saying, back to the studio.
// Then they stand by (the reporter on her phone to the desk) until the
// scene winds down, pack up, drop the mast and go.
//
// In the game: an incident with responders on scene for a while (a fire the
// engines are working, a shooting with squads on the block) near the player
// gets a crew; one story at a time, and a while between stories. The
// station's helicopter, Sky 7, is the police helicopter's code
// (services/AirSupport.cpp): it flies on big chases and second-alarm fires.

#include "CityServices.h"

#include "../services/Places.h"
#include "../services/Services.h"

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
    RToSpot = 120, RWait, RLive, RStandBy, RToVan,      // the reporter
    CToRear = 130, CCarry, CSet, CFilm, CPack, CToVan,  // the photographer
};
// Where the crew are together (Crew::slot).
enum NewsStep { Setting = 0, Live, StandingBy, Wrapping, Boarding };

constexpr float kMastUp = 25.0f;   // seconds for the mast to go all the way up
constexpr float kMastDown = 18.0f;

// How long a line takes to say, roughly (the voice is made elsewhere).
float secondsToSay(const std::string& text)
{
    int words = 1;
    for (char ch : text)
        if (ch == ' ')
            ++words;
    return 0.8f + 0.42f * float(words);
}

struct Reporter {
    const char* name;
    int voice; // story::MissionVoice voice numbers (MissionVoice.cpp)
};
constexpr Reporter kReporters[2] = {{"Lena Shaw", 6}, {"Dale Kowalczyk", 4}};

} // namespace

// ---- The assignment desk -----------------------------------------------------------------------

void CityServices::newsDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    (void)people;
    m_newsCooldown = std::max(0.0f, m_newsCooldown - 1.0f); // (once a second)
    if (!in.services || m_newsModel < 0)
        return;
    const glm::vec2 me = flat(in.player);
    // How long each incident has had responders working it.
    std::unordered_map<uint32_t, float> age;
    const Incident* best = nullptr;
    float bestScore = 0.0f;
    for (const Incident& i : in.services->incidents()) {
        if (i.closed || i.type == Incident::Type::Hoax || i.type == Incident::Type::Medical)
            continue;
        if (glm::length(flat(i.position) - me) > crewRange * 1.2f)
            continue;
        int police = 0, engines = 0, medics = 0;
        for (const auto& u : in.services->units()) {
            if (u->incident != i.id)
                continue;
            const bool there = u->phase == ServiceUnit::Phase::OnScene || u->phase == ServiceUnit::Phase::Staging;
            if (!there)
                continue;
            if (u->kind == UnitKind::Police)
                ++police;
            else if (u->kind == UnitKind::FireEngine)
                ++engines;
            else
                ++medics;
        }
        // Big enough for the desk: engines working a fire, two squads on a crime scene, or a
        // bad accident with both police and paramedics at it.
        const bool story = i.type == Incident::Type::Fire ? engines > 0
                           : i.type == Incident::Type::Crime ? police >= 2
                                                              : police >= 1 && medics >= 1;
        const auto it = m_storyAge.find(i.id);
        const float t = (it == m_storyAge.end() ? 0.0f : it->second) + (story ? 1.0f : 0.0f);
        age[i.id] = t;
        if (!story || t < newsAfter || m_storiesCovered.count(i.id))
            continue;
        const float score = float(i.alarm) * 10.0f + float(police + engines * 2 + medics) + (i.structureFire ? 15.0f : 0.0f);
        if (score > bestScore) {
            bestScore = score;
            best = &i;
        }
    }
    m_storyAge.swap(age);
    if (best && m_newsCooldown <= 0.0f && crewsOut(CrewKind::News) == 0) {
        if (startNewsCrew(w, traffic, flat(best->position), best->id, best->what.c_str()))
            m_storiesCovered.insert(best->id);
        else
            m_newsCooldown = 30.0f; // (no road to it now: try again in a while)
    }
}

bool CityServices::sendNewsCrew(const World& w, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near,
                                const EmergencyServices* services)
{
    (void)people;
    // The nearest open incident; failing that the latest one that's over (the aftermath's still a
    // story); failing that, right here.
    const Incident* best = nullptr;
    float bestD = 220.0f;
    if (services)
        for (const Incident& i : services->incidents()) {
            if (i.closed || i.type == Incident::Type::Hoax)
                continue;
            const float d = glm::length(flat(i.position) - near);
            if (d < bestD) {
                bestD = d;
                best = &i;
            }
        }
    if (!best && services)
        for (const Incident& i : services->incidents())
            if (i.closed && i.type != Incident::Type::Hoax && glm::length(flat(i.position) - near) < 220.0f && (!best || i.time > best->time))
                best = &i;
    if (best)
        m_storiesCovered.insert(best->id);
    if (!startNewsCrew(w, traffic, best ? flat(best->position) : near, best ? best->id : 0u, best ? best->what.c_str() : "a police call"))
        return false;
    m_crews.back()->marked = best && best->closed; // (over before they got there: the lines say so)
    return true;
}

bool CityServices::startNewsCrew(const World& w, TrafficSystem& traffic, glm::vec2 scene, uint32_t story, const char* what)
{
    if (m_newsModel < 0)
        return false;
    // Park on the nearest street to the scene, 30-50 m back along it (the police have the block
    // in front), facing the scene so the mast and the camera look down the street at it.
    Face f;
    if (!faceAt(w, scene, f, 45.0f))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    if (!g.street || g.length() < 30.0f)
        return false;
    const float atScene = glm::dot(scene - g.from, g.drive);
    // Behind the scene in the direction of travel means the truck faces it from upstream.
    float along = atScene - 40.0f;
    if (along < 8.0f)
        along = std::min(atScene + 40.0f, g.length() - 8.0f); // (the other way: it'll face away, the camera still looks back)
    along = std::clamp(along, 8.0f, std::max(8.0f, g.length() - 8.0f));
    const glm::vec2 target = g.lane(along);
    glm::vec2 away = target - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = -g.drive;
    const glm::vec2 from = target + glm::normalize(away) * 200.0f;
    Crew& c = newCrew(CrewKind::News);
    TrafficAgent* a = traffic.spawnService(w, m_newsModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        std::printf("[city] the KSHY-7 live truck couldn't get to the scene (no road)\n");
        return false;
    }
    c.agent = a->id;
    c.story = story;
    c.sceneAt = scene;
    c.face = f;
    c.along = along;
    c.reporter = int(c.id % 2u);
    c.slot = Setting;
    a->lightsOn = false;
    a->orders.speedCap = 17.0f;
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 2.0f;
    traffic.setDestination(w, *a, target, true);
    m_storyWhat = what ? what : "";
    ++m_newsCrews;
    std::printf("[city] KSHY-7 news crew %u is on its way: %s (incident %u)\n", c.id, m_storyWhat.c_str(), story);
    return true;
}

// ---- The live hit --------------------------------------------------------------------------------

void CityServices::stepNews(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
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
    };
    if (!a) {
        standDown();
        c.tripodOut = false;
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        // The mast comes down before the wheels turn.
        c.mast = std::max(0.0f, c.mast - dt / kMastDown);
        a->hold = c.mast > 0.0f;
        a->orders.active = c.mast <= 0.0f ? false : a->orders.active;
        if (c.mast <= 0.0f)
            m_newsCooldown = std::max(m_newsCooldown, newsCooldown);
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
    const glm::vec2 rear = flat(a->position) - f * (a->halfLength + 1.2f);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        const bool stuck = c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - c.sceneAt) < 90.0f;
        if (!a->arrived && !stuck)
            return;
        if (!a->arrived)
            std::printf("[city] %s %u: boxed in short of the scene, they set up from here\n", crewName(c.kind), c.id);
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.slot = Setting;
        const ResponderLook looks[2] = {c.reporter == 0 ? ResponderLook::Reporter : ResponderLook::ReporterMale, ResponderLook::CameraOp};
        for (int i = 0; i < 2; ++i) {
            const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) + right * ((i == 0 ? -1.0f : 1.0f) * (a->halfWidth + 0.5f));
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[i]), glm::vec3(door.x, 0.0f, door.y), a->yaw,
                                                      kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                c.jobs.push_back({});
                c.jobs.back().stage = i == 0 ? RToSpot : CToRear;
            }
        }
        if (c.people.empty())
            c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    // The mast: up while they work, down as they wrap.
    if (c.slot < Wrapping)
        c.mast = std::min(1.0f, c.mast + dt / kMastUp);
    else
        c.mast = std::max(0.0f, c.mast - dt / kMastDown);

    // You're told who went live from here, once, however the visit ends after the hit.
    auto tellWentLive = [&]() {
        if (c.said == 0 || c.loaded)
            return;
        c.loaded = true;
        CityEvent e;
        e.kind = CityEvent::Kind::Message;
        e.position = a->position;
        e.text = std::string("KSHY-7 went live from here: ") + m_storyWhat;
        m_events.push_back(e);
    };
    size_t onJob = tendCrew(c, people, flat(a->position));
    for (uint32_t id : c.people) // (back in the truck counts as on the job)
        if (const Pedestrian* p = people.find(id); p && p->hidden)
            ++onJob;
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        std::printf("[city] %s %u: %s, the truck leaves\n", crewName(c.kind), c.id,
                    c.said > 0 ? "the crew's scattered after the hit" : "nobody left to go live");
        tellWentLive();
        c.tripodOut = false;
        standDown();
        c.phase = Crew::Phase::Leaving;
        return;
    }

    // The stand-up spot: on the sidewalk beside wherever the truck ended up (it may have pulled in
    // across the street from the face it was sent to), a little along toward the scene; the camera
    // a few metres further back along the kerb, so the scene is over the reporter's shoulder.
    Face vf = c.face;
    faceAt(w, flat(a->position), vf, 7.5f);
    const FaceGeometry vg = faceGeometry(w, vf);
    const float len = std::max(vg.length(), 12.0f);
    const float alongVan = glm::dot(flat(a->position) - vg.from, vg.drive);
    const float alongScene = glm::dot(c.sceneAt - vg.from, vg.drive);
    const float dir = alongScene >= alongVan ? 1.0f : -1.0f;
    const float alongStand = std::clamp(alongVan + dir * std::clamp(std::abs(alongScene - alongVan) - 18.0f, 2.0f, 10.0f), 5.0f, len - 5.0f);
    const glm::vec2 standAt = vg.kerb(alongStand, 2.0f);
    const glm::vec2 camAt = vg.kerb(alongStand - dir * 3.6f, 2.0f);
    glm::vec2 toScene = standAt - camAt;
    toScene = glm::length(toScene) > 0.1f ? glm::normalize(toScene) : f;
    auto ground = [&](glm::vec2 p) { return people.groundHeight(w, p); };

    // Is the scene still a scene? (Responders still there, the incident still open.)
    bool live = false;
    if (in.services) {
        for (const Incident& i : in.services->incidents())
            if (i.id == c.story && !i.closed)
                live = true;
        for (const auto& u : in.services->units())
            if ((u->phase == ServiceUnit::Phase::OnScene || u->phase == ServiceUnit::Phase::Staging) &&
                glm::length(u->scene - c.sceneAt) < 70.0f)
                live = true;
    }
    c.quietFor = live ? 0.0f : c.quietFor + dt;

    std::vector<Pedestrian*> crew;
    for (uint32_t id : c.people)
        crew.push_back(people.find(id));
    Pedestrian* reporter = nullptr;
    for (size_t i = 0; i < crew.size(); ++i)
        if (const int st = c.jobs[i].stage; st >= RToSpot && st <= RToVan)
            reporter = crew[i];
    // Where the reporter actually stands (the planned spot can be blocked by parked cars, a
    // crowd, a fence: they set up wherever they got to, like a real crew would).
    const glm::vec2 reporterAt = reporter && !reporter->hidden ? flat(reporter->position) : standAt;
    const glm::vec2 lensAt = c.tripodOut ? flat(c.tripod) : camAt;

    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* p = crew[i];
        Crew::Job& j = c.jobs[i];
        if (!working(p))
            continue;
        j.time += dt;
        switch (j.stage) {
        // ---- The reporter ----
        case RToSpot:
            goTo(*p, standAt, 1.5f, 0.4f);
            faceTo(*p, camAt);
            doing(*p, Pedestrian::Action::None);
            if (near(*p, standAt, 0.6f) || j.time > 45.0f) {
                if (!near(*p, standAt, 0.6f))
                    std::printf("[city] %s %u: the reporter couldn't get to the spot, going live from where she stands\n", crewName(c.kind), c.id);
                j.stage = RWait;
                j.time = 0.0f;
            }
            break;
        case RWait:
            // Checking her hair in the lens, waiting for the camera and the mast.
            p->orders.hasGoal = false;
            faceTo(*p, lensAt);
            doing(*p, Pedestrian::Action::None);
            if (c.tripodOut && c.mast > 0.95f && c.slot == Setting) {
                c.slot = Live;
                c.line = 0;
                c.nextLine = 1.5f;
                for (Crew::Job& k : c.jobs)
                    k.time = 0.0f;
            }
            if (c.slot == Live) {
                j.stage = RLive;
                j.time = 0.0f;
            }
            break;
        case RLive: {
            p->orders.hasGoal = false;
            faceTo(*p, lensAt);
            doing(*p, Pedestrian::Action::Work, motion::Activity::Report);
            c.nextLine -= dt;
            if (c.nextLine <= 0.0f) {
                // What she says: who and where, what happened and what's being done about it, back to you.
                const Reporter& r = kReporters[c.reporter & 1];
                const std::string place = services::radioPlace(w, glm::vec3(c.sceneAt.x, 0.0f, c.sceneAt.y));
                const bool fire = m_storyWhat.find("fire") != std::string::npos;
                const double hour = in.hourOfDay >= 0.0f ? double(in.hourOfDay) : std::fmod(in.clock, 24.0);
                const char* greeting = hour < 12.0 ? "Good morning" : hour < 17.5 ? "Good afternoon" : "Good evening";
                std::string text;
                const uint32_t seed = c.id;
                switch (c.line) {
                case 0:
                    text = std::string(greeting) + ", I'm " + r.name + ", live for KSHY-7 Eyewitless News at " + place + ", where " +
                           (fire ? (c.marked ? "firefighters have just put out " + m_storyWhat + " behind me."
                                             : "firefighters are still working " + m_storyWhat + " behind me.")
                                 : (c.marked ? "police are wrapping up after " + m_storyWhat + "."
                                             : "police have the block taped off after " + m_storyWhat + "."));
                    break;
                case 1:
                    text = fire ? (seed % 2 ? "The fire department tells us the call came in a short while ago. Crews got water on it fast, but you can still see the smoke from here. No word yet on how it started."
                                            : "Engines from across the district are on the scene. Neighbours tell me they heard the alarms and saw the smoke before the first engine arrived. Nobody is believed trapped.")
                                : (seed % 2 ? "Shy Town police are not saying much yet, but neighbours tell me they heard it from blocks away. Detectives are canvassing the block now, and officers are asking anyone with video to come forward."
                                            : "Police have one lane open and the rest of the block shut while they work the scene. We've seen evidence markers in the street. No arrests have been announced.");
                    break;
                default:
                    text = std::string("We'll have more on this at ten. Reporting live from ") + place + ", " + r.name + ", KSHY-7 Eyewitless News. Back to you.";
                    break;
                }
                CityEvent e;
                e.kind = CityEvent::Kind::Spoken;
                e.position = p->position + glm::vec3(0.0f, 1.5f, 0.0f);
                e.who = std::string(r.name) + ", KSHY-7";
                e.voice = r.voice;
                e.text = text;
                m_events.push_back(e);
                ++m_liveHits;
                ++c.said;
                c.nextLine = secondsToSay(text) + 0.6f;
                if (++c.line >= 3) {
                    j.stage = RStandBy;
                    j.time = 0.0f;
                    c.slot = StandingBy;
                    c.hook = 0.0f;
                }
            }
            break;
        }
        case RStandBy:
            // Off air: on the phone to the desk, waiting to see if it's worth another hit.
            p->orders.hasGoal = false;
            faceTo(*p, c.sceneAt);
            doing(*p, Pedestrian::Action::Work, j.time > 4.0f ? motion::Activity::PhoneCall : motion::Activity::None);
            if (c.slot == Wrapping) {
                j.stage = RToVan;
                j.time = 0.0f;
            }
            break;
        case RToVan: {
            const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) - right * (a->halfWidth + 0.5f);
            goTo(*p, door, 1.5f, 0.4f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, door, 0.7f) || j.time > 45.0f)
                p->hidden = true;
            break;
        }
        // ---- The photographer ----
        case CToRear:
            goTo(*p, rear, 1.5f, 0.4f);
            faceTo(*p, flat(a->position));
            doing(*p, Pedestrian::Action::None);
            if (near(*p, rear, 0.7f) || j.time > 40.0f) {
                j.stage = CCarry;
                j.time = 0.0f;
            }
            break;
        case CCarry: {
            // The sticks and the camera out of the back, carried to a spot a few steps back from
            // wherever the reporter is standing.
            glm::vec2 back = reporterAt - camAt;
            back = glm::length(back) > 0.5f ? glm::normalize(back) : toScene;
            const glm::vec2 spot = reporter && j.time > 20.0f ? reporterAt - back * 3.6f : camAt;
            goTo(*p, spot, 1.3f, 0.4f);
            faceTo(*p, reporterAt);
            doing(*p, Pedestrian::Action::Carry);
            if (near(*p, spot, 0.6f) || j.time > 50.0f) {
                if (!near(*p, spot, 0.6f))
                    std::printf("[city] %s %u: the photographer couldn't get to the spot, setting up where he is\n", crewName(c.kind), c.id);
                j.stage = CSet;
                j.time = 0.0f;
            }
            break;
        }
        case CSet:
            // Legs out, camera on, framed up on the reporter: the sticks go down right where he is.
            p->orders.hasGoal = false;
            faceTo(*p, reporterAt);
            doing(*p, Pedestrian::Action::Kneel);
            if (j.time > 4.0f) {
                const glm::vec2 here = flat(p->position);
                glm::vec2 lens = reporterAt - here;
                lens = glm::length(lens) > 0.3f ? glm::normalize(lens) : toScene;
                const glm::vec2 sticks = here + lens * 0.6f;
                c.tripod = glm::vec3(sticks.x, ground(sticks), sticks.y);
                c.tripodYaw = std::atan2(lens.x, lens.y);
                c.tripodOut = true;
                j.stage = CFilm;
                j.time = 0.0f;
            }
            break;
        case CFilm: {
            // Behind the camera, an eye on the viewfinder.
            const glm::vec2 lens = forwardOf(c.tripodYaw);
            const glm::vec2 behind = flat(c.tripod) - lens * 0.75f;
            goTo(*p, behind, 1.0f, 0.2f);
            faceTo(*p, reporterAt);
            doing(*p, Pedestrian::Action::None);
            if (c.slot == Wrapping) {
                j.stage = CPack;
                j.time = 0.0f;
            }
            break;
        }
        case CPack:
            goTo(*p, flat(c.tripod) - forwardOf(c.tripodYaw) * 0.6f, 1.0f, 0.3f);
            faceTo(*p, flat(c.tripod));
            doing(*p, Pedestrian::Action::Kneel);
            if (j.time > 4.0f) {
                c.tripodOut = false;
                j.stage = CToVan;
                j.time = 0.0f;
            }
            break;
        case CToVan: {
            goTo(*p, rear, 1.3f, 0.5f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::Carry);
            if (near(*p, rear, 0.8f) || j.time > 45.0f)
                p->hidden = true;
            break;
        }
        default: break;
        }
    }

    // The live shot in the street (when the sidewalk couldn't be had): traffic goes round the
    // camera and the reporter, not through them.
    if (c.tripodOut && reporter && !reporter->hidden) {
        WorkZone z;
        const glm::vec2 mid = (flat(c.tripod) + reporterAt) * 0.5f;
        glm::vec2 fwd = reporterAt - flat(c.tripod);
        fwd = glm::length(fwd) > 0.3f ? glm::normalize(fwd) : forwardOf(c.tripodYaw);
        z.centre = mid;
        z.forward = fwd;
        z.halfLength = glm::length(reporterAt - flat(c.tripod)) * 0.5f + 1.5f;
        z.halfWidth = 1.6f;
        m_workZones.push_back(z);
    }
    // One of them gone: the other does what's left (a one-man band, like a small station).
    if (c.people.size() == 1 && !c.jobs.empty()) {
        Crew::Job& j = c.jobs[0];
        if (!c.tripodOut && c.slot == Setting && (j.stage == RWait || j.stage == RToSpot) && j.time > 20.0f) {
            j.stage = CToRear;
            j.time = 0.0f;
        } else if (c.tripodOut && c.slot == Setting && j.stage == CFilm) {
            j.stage = RToSpot; // (the camera rolls on its own)
            j.time = 0.0f;
        }
    }
    // Nobody ever got to go live (both scared off and come back late, say): wrap after a while anyway.
    if (c.slot == Setting && c.phaseTime > 240.0f) {
        std::printf("[city] %s %u: four minutes and no live hit, they pack up\n", crewName(c.kind), c.id);
        c.slot = Wrapping;
        c.hook = 0.0f;
    }
    if (c.slot == StandingBy) {
        c.hook += dt;
        // The scene's wound down (or they've waited long enough): that's a wrap.
        if ((c.quietFor > 30.0f && c.hook > 45.0f) || c.hook > 150.0f) {
            std::printf("[city] %s %u: that's a wrap (%s)\n", crewName(c.kind), c.id, c.quietFor > 30.0f ? "the scene's cleared" : "waited long enough");
            c.slot = Wrapping;
            c.hook = 0.0f;
        }
    }
    if (c.slot == Wrapping) {
        c.hook += dt;
        bool allIn = true;
        for (Pedestrian* p : crew)
            if (p && !p->hidden)
                allIn = false;
        // (Anyone still out after a minute of wrapping was scared off: the truck doesn't wait.)
        if (allIn || c.hook > 60.0f) {
            for (uint32_t id : c.people)
                people.remove(id);
            c.people.clear();
            c.jobs.clear();
            c.tripodOut = false;
            tellWentLive();
            c.phase = Crew::Phase::Leaving;
        }
    }
}

} // namespace sandbox::city
