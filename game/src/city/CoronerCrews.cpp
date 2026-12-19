// The Crook County Medical Examiner (city/CityServices.h).
//
// Modelled on how a big county's medical examiner works a death scene: police
// hold the scene, the medical examiner's office is notified (by the paramedics
// when they call it, "DOA, requesting the coroner", or by police), and a
// removal van with two staff comes out. A death investigator photographs the
// body where it lies from a few sides and looks it over; the other brings the
// cot from the back of the van; the body goes into a bag on the cot, is
// strapped down and wheeled to the van, and is driven to the morgue. In the
// game a body near the player that's lain a while (sooner once paramedics have
// covered it) gets the van. Out of sight, the van finishes the job on its own.

#include "CityServices.h"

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

float wrapAngle(float a)
{
    while (a > kPi)
        a -= 2.0f * kPi;
    while (a < -kPi)
        a += 2.0f * kPi;
    return a;
}

// The crew's jobs. The investigator photographs and examines; the removal tech brings the cot.
enum CoronerStage {
    ToBody = 90, Photo, Examine, StandBy,  // the investigator
    ToRear, CotOut, CotWheel, CotWait,      // the removal tech
};
// What the pair are doing together once the body's ready to move (Crew::slot).
enum CoronerStep { Separate = 0, Bagging, Lifting, Pushing, Boarding };

constexpr int kPhotos = 4;          // shots from around the body
constexpr float kCotHeight = 0.82f; // the mattress, off the ground

} // namespace

// ---- The director ------------------------------------------------------------------------------

void CityServices::coronerDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people)
{
    const glm::vec2 me = flat(in.player);
    std::unordered_map<uint32_t, float> lying;
    uint32_t due = 0;
    float dueBy = 0.0f;
    for (const auto& pp : people.people()) {
        const Pedestrian* p = pp.get();
        if (!p->wounds.dead || p->hidden || p->keep || p->riding || p->state == Pedestrian::State::Carried || p->dog ||
            m_bodiesClaimed.count(p->id))
            continue;
        if (glm::length(flat(p->position) - me) > crewRange)
            continue;
        // Paramedics still working on them: not yet (they cover the body when they call it).
        bool medics = false;
        if (!p->wounds.covered)
            for (const auto& qq : people.people()) {
                const Pedestrian* q = qq.get();
                if (q->role == Pedestrian::Role::Paramedic && !q->hidden && glm::length(flat(q->position) - flat(p->position)) < 12.0f) {
                    medics = true;
                    break;
                }
            }
        auto it = m_bodyLying.find(p->id);
        const float t = (it == m_bodyLying.end() ? 0.0f : it->second) + 1.0f; // (once a second)
        lying[p->id] = t;
        const float after = p->wounds.covered ? coronerAfterCovered : coronerAfter;
        if (!medics && t >= after && t - after > dueBy) {
            dueBy = t - after;
            due = p->id;
        }
    }
    m_bodyLying.swap(lying);
    if (due && crewsOut(CrewKind::Coroner) < 2)
        if (!sendCoroner(w, traffic, people, due))
            m_bodyLying[due] = 0.0f; // (no road to it now: try again in a while)
}

bool CityServices::sendCoroner(const World& w, TrafficSystem& traffic, PedestrianSystem& people, uint32_t bodyId)
{
    const Pedestrian* body = people.find(bodyId);
    if (!body || !body->wounds.dead || body->hidden || m_coronerModel < 0 || m_bodiesClaimed.count(bodyId))
        return false;
    const glm::vec2 at = flat(body->position);
    Face f;
    glm::vec2 target = at;
    if (faceAt(w, at, f, 40.0f)) {
        const FaceGeometry g = faceGeometry(w, f);
        if (g.length() > 14.0f)
            target = g.lane(std::clamp(glm::dot(at - g.from, g.drive) + 3.0f, 7.0f, g.length() - 7.0f));
    }
    glm::vec2 away = target - flat(m_player);
    if (glm::length(away) < 1.0f)
        away = {1.0f, 0.0f};
    const glm::vec2 from = target + glm::normalize(away) * 170.0f;
    Crew& c = newCrew(CrewKind::Coroner);
    TrafficAgent* a = traffic.spawnService(w, m_coronerModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        std::printf("[city] the medical examiner's van couldn't get to body %u (no road)\n", bodyId);
        return false;
    }
    c.agent = a->id;
    c.body = bodyId;
    m_bodiesClaimed.insert(bodyId);
    a->lightsOn = false; // (no hurry, no lights)
    a->orders.speedCap = 13.0f;
    a->orders.pullOver = 1.2f;
    a->orders.stopShort = 2.0f;
    traffic.setDestination(w, *a, target, true);
    std::printf("[city] the medical examiner's van is on its way for body %u%s\n", bodyId, body->wounds.covered ? " (called by paramedics)" : "");
    return true;
}

// ---- The removal ---------------------------------------------------------------------------------

void CityServices::stepCoroner(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    Pedestrian* body = c.body ? people.find(c.body) : nullptr;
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
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        a->hold = false;
        a->orders.active = false;
        return;
    }
    if (!body && !c.loaded) {
        // Gone before they got to it (tidied away, taken by someone else): back in and off.
        std::printf("[city] %s %u: the body was gone before they got to it\n", crewName(c.kind), c.id);
        m_bodiesClaimed.erase(c.body);
        c.body = 0;
        c.bagged = false;
        c.cotOut = false;
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.jobs.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 f = forwardOf(a->yaw), right{f.y, -f.x};
    const glm::vec2 rear = flat(a->position) - f * (a->halfLength + 1.25f);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && body && glm::length(flat(a->position) - flat(body->position)) < 50.0f))
            return;
        if (!a->arrived)
            std::printf("[city] %s %u: boxed in short of the scene, they walk from here\n", crewName(c.kind), c.id);
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.slot = Separate;
        const ResponderLook looks[2] = {ResponderLook::Coroner, ResponderLook::CoronerFemale};
        for (int i = 0; i < 2; ++i) {
            const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) + right * ((i == 0 ? 1.0f : -1.0f) * (a->halfWidth + 0.5f));
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(looks[(c.id + uint32_t(i)) % 2]),
                                                      glm::vec3(door.x, 0.0f, door.y), a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                c.jobs.push_back({});
                c.jobs.back().stage = i == 0 ? ToBody : ToRear;
            }
        }
        if (c.people.empty())
            c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    const size_t onJob = tendCrew(c, people, flat(a->position));
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.people.empty() || c.lostCrew > 45.0f) {
        std::printf("[city] %s %u: nobody left to do it, the van leaves\n", crewName(c.kind), c.id);
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 at = body ? flat(body->position) : rear;
    // The cot's place beside the body (on the van's side of it), lined up with it.
    glm::vec2 toVan = rear - at;
    if (glm::length(toVan) < 0.5f)
        toVan = -f;
    toVan = glm::normalize(toVan);
    const glm::vec2 cotBy = at + toVan * 1.0f;
    auto cotGround = [&](glm::vec2 p) { return people.groundHeight(w, p) + kCotHeight; };
    // Move the cot toward `to` while its handlers are at its ends (one at the head, one at the
    // feet, or the one pushing it alone at the head).
    auto wheelCot = [&](glm::vec2 to, const std::vector<Pedestrian*>& handlers, float speed) {
        const glm::vec2 d = to - flat(c.cot);
        const float len = glm::length(d);
        const glm::vec2 dir{std::sin(c.cotYaw), std::cos(c.cotYaw)};
        bool ready = true;
        for (size_t i = 0; i < handlers.size(); ++i) {
            Pedestrian* p = handlers[i];
            const glm::vec2 end = flat(c.cot) + dir * (i == 0 ? -1.15f : 1.15f);
            goTo(*p, end, 2.0f, 0.15f);
            faceTo(*p, flat(c.cot));
            doing(*p, Pedestrian::Action::Carry);
            if (!near(*p, end, 0.45f))
                ready = false;
        }
        if (ready && len > 0.05f) {
            const glm::vec2 step = d / len * std::min(len, speed * dt);
            c.cot += glm::vec3(step.x, 0.0f, step.y);
            if (len > 0.3f) {
                const float want = std::atan2(d.x, d.y);
                c.cotYaw += std::clamp(wrapAngle(want - c.cotYaw), -dt * 0.9f, dt * 0.9f);
            }
        }
        c.cot.y = cotGround(flat(c.cot));
        return len < 0.25f;
    };

    std::vector<Pedestrian*> crew;
    for (uint32_t id : c.people)
        crew.push_back(people.find(id));
    if (c.slot == Separate) {
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = crew[i];
            Crew::Job& j = c.jobs[i];
            if (!working(p))
                continue;
            j.time += dt;
            switch (j.stage) {
            case ToBody: {
                const glm::vec2 spot = at + glm::vec2(toVan.y, -toVan.x) * 2.2f;
                goTo(*p, spot, 1.4f, 0.4f);
                faceTo(*p, at);
                doing(*p, Pedestrian::Action::None);
                if (near(*p, spot, 0.6f) || j.time > 60.0f) {
                    j.stage = Photo;
                    j.time = 0.0f;
                    j.count = 0;
                }
                break;
            }
            case Photo: {
                // Round the body a quarter turn at a time, the camera up to the eye for each shot.
                const float ang = std::atan2(toVan.x, toVan.y) + kPi * 0.5f + float(j.count) * kPi * 0.5f;
                const glm::vec2 spot = at + glm::vec2(std::sin(ang), std::cos(ang)) * 2.2f;
                goTo(*p, spot, 1.0f, 0.35f);
                faceTo(*p, at);
                const bool there = near(*p, spot, 0.6f) || j.time > 12.0f;
                doing(*p, Pedestrian::Action::None, there ? motion::Activity::PhoneText : motion::Activity::None);
                // The shot only once the camera has been up at the eye a moment (a long walk
                // round mustn't let it fire on the step they arrive).
                j.held = there ? j.held + dt : 0.0f;
                if (there && j.held > 1.2f && j.time > 2.5f) {
                    ++m_photos;
                    ++j.count;
                    j.time = 0.0f;
                    j.held = 0.0f;
                    if (j.count >= kPhotos)
                        j.stage = Examine;
                }
                break;
            }
            case Examine:
                // Gloved, down beside the body: a look over the injuries, the pockets for ID.
                goTo(*p, at + glm::vec2(-toVan.y, toVan.x) * 0.8f, 1.0f, 0.3f);
                faceTo(*p, at);
                doing(*p, Pedestrian::Action::Kneel);
                if (j.time > 12.0f) {
                    c.marked = true; // (examined)
                    j.stage = StandBy;
                    j.time = 0.0f;
                }
                break;
            case StandBy:
                p->orders.hasGoal = false;
                faceTo(*p, at);
                doing(*p, Pedestrian::Action::None);
                break;
            case ToRear:
                goTo(*p, rear, 1.4f, 0.4f);
                faceTo(*p, flat(a->position));
                doing(*p, Pedestrian::Action::None);
                if (near(*p, rear, 0.7f) || j.time > 40.0f) {
                    j.stage = CotOut;
                    j.time = 0.0f;
                }
                break;
            case CotOut:
                // The back doors open, the cot rolled out, its legs dropped.
                p->orders.hasGoal = false;
                faceTo(*p, flat(a->position));
                doing(*p, Pedestrian::Action::Carry);
                if (j.time > 3.0f) {
                    c.cotOut = true;
                    c.cotYaw = std::atan2(-f.x, -f.y);
                    const glm::vec2 out = flat(a->position) - f * (a->halfLength + 1.2f);
                    c.cot = glm::vec3(out.x, cotGround(out), out.y);
                    j.stage = CotWheel;
                    j.time = 0.0f;
                }
                break;
            case CotWheel:
                if (wheelCot(cotBy, {p}, 1.0f) || j.time > 90.0f) {
                    if (j.time > 90.0f) {
                        std::printf("[city] %s %u: the cot couldn't be wheeled up, carried the rest\n", crewName(c.kind), c.id);
                        c.cot = glm::vec3(cotBy.x, cotGround(cotBy), cotBy.y);
                    }
                    j.stage = CotWait;
                    j.time = 0.0f;
                }
                break;
            case CotWait:
                p->orders.hasGoal = false;
                faceTo(*p, at);
                doing(*p, Pedestrian::Action::None);
                break;
            default: break;
            }
        }
        // One of them gone: the other does both jobs.
        if (c.people.size() == 1 && c.jobs[0].stage == StandBy && !c.cotOut) {
            c.jobs[0].stage = ToRear;
            c.jobs[0].time = 0.0f;
        }
        if (c.people.size() == 1 && c.jobs[0].stage == CotWait && !c.marked) {
            c.jobs[0].stage = ToBody; // (the cot waits by the body)
            c.jobs[0].time = 0.0f;
        }
        const bool cotReady = c.cotOut && glm::length(flat(c.cot) - cotBy) < 0.6f;
        if (c.marked && cotReady) {
            c.slot = Bagging;
            c.hook = 0.0f;
            for (Crew::Job& j : c.jobs)
                j.time = 0.0f;
        }
        if (c.phaseTime > 300.0f && c.slot == Separate) {
            std::printf("[city] %s %u: five minutes and the body's still not moved, bagging it now\n", crewName(c.kind), c.id);
            c.cotOut = true;
            c.cot = glm::vec3(cotBy.x, cotGround(cotBy), cotBy.y);
            c.slot = Bagging;
            c.hook = 0.0f;
        }
        return;
    }
    c.hook += dt; // (seconds in this step)
    // Both at the body (one at the head, one at the feet).
    const glm::vec2 along{std::sin(c.cotYaw), std::cos(c.cotYaw)};
    switch (CoronerStep(c.slot)) {
    case Bagging:
        // The bag unzipped beside the body, the body rolled in, zipped up.
        for (size_t i = 0; i < crew.size(); ++i)
            if (working(crew[i])) {
                goTo(*crew[i], at + along * (i == 0 ? -0.7f : 0.7f) - toVan * 0.6f, 1.0f, 0.3f);
                faceTo(*crew[i], at);
                doing(*crew[i], Pedestrian::Action::Kneel);
            }
        if (c.hook > 7.0f) {
            ++m_bagsZipped;
            c.bagged = true;
            if (body)
                body->hidden = true; // (in the bag: CityView draws it)
            c.slot = Lifting;
            c.hook = 0.0f;
        }
        break;
    case Lifting:
        // One, two, three: up onto the cot, the straps done up.
        for (size_t i = 0; i < crew.size(); ++i)
            if (working(crew[i])) {
                goTo(*crew[i], flat(c.cot) + along * (i == 0 ? -1.15f : 1.15f), 1.0f, 0.3f);
                faceTo(*crew[i], flat(c.cot));
                doing(*crew[i], Pedestrian::Action::Carry);
            }
        if (c.hook > 4.0f) {
            c.slot = Pushing;
            c.hook = 0.0f;
        }
        break;
    case Pushing: {
        std::vector<Pedestrian*> hands;
        for (Pedestrian* p : crew)
            if (working(p))
                hands.push_back(p);
        if (hands.empty())
            break;
        const glm::vec2 into = flat(a->position) - f * (a->halfLength + 0.9f);
        if (wheelCot(into, hands, 1.0f) || c.hook > 120.0f) {
            // In the back, the doors shut.
            c.cotOut = false;
            c.loaded = true;
            if (body) {
                people.remove(body->id);
                body = nullptr;
            }
            c.body = 0;
            ++m_bodiesRemoved;
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = a->position;
            e.text = "The Crook County Medical Examiner took the body away";
            m_events.push_back(e);
            std::printf("[city] %s %u: body removed to the morgue%s\n", crewName(c.kind), c.id, c.hook > 120.0f ? " (cot stuck: lifted in)" : "");
            c.slot = Boarding;
            c.hook = 0.0f;
        }
        break;
    }
    case Boarding: {
        bool allIn = true;
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = crew[i];
            if (!p || p->hidden)
                continue;
            const glm::vec2 door = flat(a->position) + f * (a->halfLength - 1.3f) + right * ((i == 0 ? 1.0f : -1.0f) * (a->halfWidth + 0.5f));
            goTo(*p, door, 1.4f, 0.4f);
            p->orders.hasFace = false;
            doing(*p, Pedestrian::Action::None);
            if (near(*p, door, 0.7f) || c.hook > 40.0f)
                p->hidden = true;
            else
                allIn = false;
        }
        if (allIn) {
            for (uint32_t id : c.people)
                people.remove(id);
            c.people.clear();
            c.jobs.clear();
            c.phase = Crew::Phase::Leaving;
        }
        break;
    }
    default: break;
    }
}

} // namespace sandbox::city
