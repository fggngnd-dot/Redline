// The building sites' trucks and trades (city/CityServices.h).
//
// What the player wrecks comes back the slow way (construction/Construction.h):
// a ruin is cleared, the lot fenced, footings dug and poured, a frame put up,
// closed in and finished, over in-game days. Each stage needs things brought to
// it (construction::Need). Near the player, in working hours (7 AM - 5 PM), the
// city acts it out with real trucks and people:
//
//   Dig    a Cattypillar 320 excavator on the lot (it came on a lowboy): it digs
//          and swings its buckets onto the spoil heap or into a dump truck
//   Haul   a Ironhead Granite dump truck at the gate: loaded by the
//          excavator (debris out), or tipping a load of fill (finishing)
//   Pour   a Stonebridge ready-mix truck: drum turning, chute swung out
//          over the forms, the driver at the chute
//   Lift   a Liftway boom truck: outriggers down, the boom up and slewing
//          loads off its deck onto the frame, a rigger signalling
//   Crew   a pickup and two or three builders who work at the site's work spots
//          until five
//
// A site out of sight serves itself (ConstructionSystem::selfServe): only the
// nearest few in sight are "crewed". A truck that can't do its job (no road at
// the gate, nobody to load it) still gets the need marked, with a log line
// saying why, so a site never stalls on the city.

#include "CityServices.h"

#include "../construction/Construction.h"
#include "../Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

namespace {

using construction::Need;
using construction::Site;
using construction::Stage;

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

void truckPose(const TrafficAgent& a, glm::vec3& pos, glm::quat& rot)
{
    pos = a.position;
    rot = glm::angleAxis(a.yaw, glm::vec3(0, 1, 0));
    if (a.car) {
        pos = a.car->current.position;
        rot = a.car->current.rotation;
    }
}

float approach(float v, float target, float step) { return v < target ? std::min(target, v + step) : std::max(target, v - step); }

float wrapAngle(float a)
{
    while (a > kPi)
        a -= 2.0f * kPi;
    while (a < -kPi)
        a += 2.0f * kPi;
    return a;
}

float approachAngle(float v, float target, float step) { return v + std::clamp(wrapAngle(target - v), -step, step); }

// Stages of the trades' jobs.
enum SiteStage {
    BuildWalk = 70, BuildWork, BuildBack, BuildDone,           // builders: to a work spot, work, back to the pickup
    DriverOut = 80, DriverWork, DriverBack, DriverDone,        // the mixer driver at the chute, the boom truck's rigger
};

const char* needName(uint8_t n)
{
    switch (n) {
    case construction::Haul: return "dump truck";
    case construction::Dig: return "excavator";
    case construction::Pour: return "ready-mix truck";
    case construction::Lift: return "boom truck";
    case construction::Crew: return "builders";
    default: return "crew";
    }
}

// The kerb face of the site's block nearest its gate, and how far along it the gate is.
bool siteFace(const World& w, const Site& s, Face& out, float& along)
{
    const int bx = w.blockX(s.centre.x), bz = w.blockZ(s.centre.y);
    float best = 20.0f;
    bool found = false;
    for (int side = 0; side < 4; ++side) {
        const Face f{bx, bz, side};
        const FaceGeometry g = faceGeometry(w, f);
        if (!g.street)
            continue;
        const float len = g.length();
        if (len < 16.0f)
            continue;
        const float a = std::clamp(glm::dot(s.gate - g.from, g.drive), 6.0f, len - 6.0f);
        const float d = glm::length(g.kerb(a) - s.gate);
        if (d < best) {
            best = d;
            out = f;
            along = a;
            found = true;
        }
    }
    return found;
}

// Excavator poses (absolute angles of boom, stick and bucket teeth, radians up from level).
struct ArmPose {
    float boom, stick, bucket;
};
constexpr ArmPose kRest{0.55f, -1.6f, -2.6f};
constexpr ArmPose kReach{0.02f, -0.75f, -0.9f};
constexpr ArmPose kScoop{0.12f, -1.8f, -0.1f};
constexpr ArmPose kLift{0.85f, -0.6f, 0.6f};
constexpr ArmPose kDump{0.85f, -0.6f, -1.7f};

} // namespace

void excavatorJoints(const ExcavatorShape& s, const Excavator& e, glm::vec3& foot, glm::vec3& boomTip, glm::vec3& stickTip,
                     glm::vec3& teeth)
{
    const glm::quat house = glm::angleAxis(e.swing, glm::vec3(0, 1, 0));
    auto dir = [](float a) { return glm::vec3(0.0f, std::sin(a), std::cos(a)); };
    const glm::vec3 f(0.0f, s.footY, s.footZ);
    const glm::vec3 b = f + dir(e.boom) * s.boomLen;
    const glm::vec3 k = b + dir(e.stick) * s.stickLen;
    const glm::vec3 t = k + dir(e.bucket) * s.bucketLen;
    foot = house * f;
    boomTip = house * b;
    stickTip = house * k;
    teeth = house * t;
}

const Site* CityServices::siteById(uint32_t id) const
{
    if (!m_sites)
        return nullptr;
    for (const Site& s : m_sites->sites())
        if (s.id == id)
            return &s;
    return nullptr;
}

void CityServices::markSite(uint32_t siteId, uint8_t need, const char* forcedWhy)
{
    const Site* s = siteById(siteId);
    if (!s || !(s->needs & need) || (s->worked & need))
        return;
    m_sites->markWorkDone(siteId, Need(need));
    if (forcedWhy) {
        ++m_siteForced;
        std::printf("[city] building site %u (%s): %s marked done without it: %s\n", siteId, construction::stageName(s->stage),
                    needName(need), forcedWhy);
    } else {
        ++m_siteNeedsMet;
    }
}

void CityServices::releaseSites()
{
    if (m_sites)
        for (uint32_t id : m_sitesCrewed)
            m_sites->setCrewed(id, false);
    m_sitesCrewed.clear();
}

bool CityServices::sendSiteCrew(const World& w, TrafficSystem& traffic, PedestrianSystem&, construction::ConstructionSystem& sites,
                                uint32_t siteId, uint8_t need)
{
    m_sites = &sites;
    const Site* s = siteById(siteId);
    if (!s)
        return false;
    if (!m_sitesCrewed.count(siteId)) {
        sites.setCrewed(siteId, true);
        m_sitesCrewed.insert(siteId);
    }
    const bool ok = need == construction::Dig ? startExcavator(w, *s) : startSiteTruck(w, traffic, *s, need);
    if (ok)
        m_siteAsked[(uint64_t(siteId) << 8) | need] = 0.0f;
    return ok;
}

void CityServices::siteDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem&)
{
    if (!m_sites)
        return;
    const bool hours = m_hour >= construction::ConstructionSystem::kWorkStart && m_hour < construction::ConstructionSystem::kWorkEnd;
    const glm::vec2 me = flat(in.player);
    // The nearest few sites in sight, with work going on.
    std::vector<std::pair<float, uint32_t>> nearby;
    if (hours)
        for (const Site& s : m_sites->sites()) {
            if (s.stage == Stage::Done)
                continue;
            const float d = glm::length(glm::max(glm::abs(me - s.centre) - s.halfSize, glm::vec2(0.0f)));
            if (d < noticeRange)
                nearby.push_back({d, s.id});
        }
    std::sort(nearby.begin(), nearby.end());
    if (int(nearby.size()) > maxSites)
        nearby.resize(size_t(maxSites));
    std::unordered_set<uint32_t> wanted;
    for (const auto& n : nearby)
        wanted.insert(n.second);
    // Out of sight (or the day's over): the site goes back to serving itself.
    for (auto it = m_sitesCrewed.begin(); it != m_sitesCrewed.end();) {
        if (!wanted.count(*it)) {
            m_sites->setCrewed(*it, false);
            it = m_sitesCrewed.erase(it);
        } else {
            ++it;
        }
    }
    for (uint32_t id : wanted)
        if (m_sitesCrewed.insert(id).second)
            m_sites->setCrewed(id, true);
    // The excavators of sites no longer acted out, or with nothing left to dig, go (out of sight).
    for (size_t i = 0; i < m_excavators.size();) {
        const Excavator& e = m_excavators[i];
        if (e.kept || e.operated || e.site == 0) { // the player's (or one parked by hand): it stays where it is
            ++i;
            continue;
        }
        const Site* s = siteById(e.site);
        const bool digging = s && (s->needs & construction::Dig);
        const float d = glm::length(e.position - me);
        if (!s || (!wanted.count(e.site) && d > 120.0f) || (!digging && !e.truck && d > 70.0f && e.phase == Excavator::Phase::Idle)) {
            m_excavators.erase(m_excavators.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    for (uint32_t id : wanted) {
        const Site* s = siteById(id);
        if (!s)
            continue;
        const uint8_t missing = uint8_t(s->needs & ~s->worked);
        for (uint8_t bit : {uint8_t(construction::Dig), uint8_t(construction::Haul), uint8_t(construction::Pour),
                            uint8_t(construction::Lift), uint8_t(construction::Crew)}) {
            if (!(missing & bit))
                continue;
            const uint64_t key = (uint64_t(id) << 8) | bit;
            // Asked a while ago and still not done (stuck in traffic, scared off): done anyway.
            if (auto it = m_siteAsked.find(key); it != m_siteAsked.end()) {
                it->second += 1.0f; // (once a second)
                if (it->second > 300.0f) {
                    markSite(id, bit, "five minutes and still not done");
                    m_siteAsked.erase(it);
                }
            }
            bool coming = false;
            if (bit == construction::Dig) {
                for (const Excavator& e : m_excavators)
                    coming |= e.site == id || e.from == id; // (the player drove off in it: the site waits it out)
            } else {
                for (const auto& c : m_crews)
                    coming |= c->kind == CrewKind::Construction && c->site == id && c->bring == bit && c->phase != Crew::Phase::Leaving;
            }
            if (coming)
                continue;
            const bool ok = bit == construction::Dig ? startExcavator(w, *s) : startSiteTruck(w, traffic, *s, bit);
            if (ok)
                m_siteAsked.emplace(key, 0.0f);
            else
                markSite(id, bit, "no road at the gate to bring it to");
        }
    }
}

bool CityServices::startExcavator(const World& w, const Site& s)
{
    for (const Excavator& e : m_excavators)
        if (e.site == s.id)
            return true;
    Excavator e;
    e.site = s.id;
    // Just inside the fence on the street side, facing into the lot.
    Face f;
    float along = 0.0f;
    glm::vec2 street = s.gate;
    if (siteFace(w, s, f, along))
        street = faceGeometry(w, f).lane(along);
    const glm::vec2 inset = glm::max(s.halfSize - glm::vec2(2.4f), glm::vec2(0.0f));
    e.position = glm::clamp(street, s.centre - inset, s.centre + inset);
    glm::vec2 in = s.centre - e.position;
    if (glm::length(in) < 0.5f)
        in = s.centre - street;
    in = glm::length(in) > 1e-3f ? glm::normalize(in) : glm::vec2(0.0f, 1.0f);
    e.yaw = std::atan2(in.x, in.y);
    e.digAt = e.position + in * std::clamp(glm::length(s.centre - e.position), 6.0f, 8.0f);
    const glm::vec2 side(in.y, -in.x);
    e.dumpAt = e.position + side * 6.0f + in * 2.0f;
    e.swing = 0.0f;
    e.id = m_nextExcavator++;
    e.ground = w.groundHeight(e.position);
    m_excavators.push_back(e);
    if (s.big) {
        // A big job has a second machine, parked at the side with its bucket on the ground.
        Excavator two = e;
        two.id = m_nextExcavator++;
        two.parked = true;
        two.position = glm::clamp(e.position + side * 7.5f - in * 1.0f, s.centre - inset, s.centre + inset);
        two.yaw = e.yaw + 0.35f;
        two.ground = w.groundHeight(two.position);
        if (glm::length(two.position - e.position) > 4.5f)
            m_excavators.push_back(two);
    }
    return true;
}

bool CityServices::startSiteTruck(const World& w, TrafficSystem& traffic, const Site& s, uint8_t need)
{
    const int model = need == construction::Haul ? m_dumpModel
                      : need == construction::Pour ? m_mixerModel
                      : need == construction::Lift ? m_boomTruckModel
                                                   : m_pickupModel;
    if (model < 0)
        return false;
    Face f;
    float gateAlong = 0.0f;
    if (!siteFace(w, s, f, gateAlong))
        return false;
    const FaceGeometry g = faceGeometry(w, f);
    const float len = g.length();
    // A free place in the line of trucks along the kerb by the gate.
    bool used[5] = {};
    for (const auto& c : m_crews)
        if (c->kind == CrewKind::Construction && c->site == s.id && c->phase != Crew::Phase::Leaving && c->slot < 5)
            used[c->slot] = true;
    static const float offsets[5] = {0.0f, 11.0f, -11.0f, 22.0f, -22.0f};
    const float truckHalf = need == construction::Crew ? 2.9f : 4.35f;
    int slot = -1;
    float centre = 0.0f;
    for (int k = 0; k < 5 && slot < 0; ++k) {
        const float a = gateAlong + offsets[k];
        if (used[k] || a < truckHalf + 1.0f || a > len - truckHalf - 1.0f)
            continue;
        slot = k;
        centre = a;
    }
    if (slot < 0)
        return false;
    const glm::vec2 target = g.lane(centre);
    Crew& c = newCrew(CrewKind::Construction);
    const uint32_t paint = need == construction::Crew ? 0x00f0f0f0u : 0u;
    TrafficAgent* a = traffic.spawnService(w, model, paint, target - g.drive * 170.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.site = s.id;
    c.bring = need;
    c.slot = slot;
    c.face = f;
    c.along = centre;
    // A dump truck coming to a site with nothing to dig brings fill (finishing: the yard).
    if (need == construction::Haul && !(s.needs & construction::Dig)) {
        c.loads = kTruckLoads;
        c.loaded = true; // (fill, to tip)
    }
    if (need == construction::Lift)
        c.slew = kPi; // stowed: the boom lies back over the deck
    a->lightsOn = need != construction::Crew;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.0f;
    traffic.setDestination(w, *a, target, true);
    return true;
}

void CityServices::stepSite(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    const Site* site = siteById(c.site);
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
        c.chute = 0.0f;
        c.rise = 0.0f;
        c.outriggers = 0.0f;
        c.hookLoaded = false;
        for (Excavator& e : m_excavators)
            if (e.truck == c.id)
                e.truck = 0;
        m_siteAsked.erase((uint64_t(c.site) << 8) | c.bring);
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
    const glm::vec2 target = g.lane(c.along);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        if (!site) {
            leave();
            return;
        }
        if (!a->arrived && !(c.phaseTime > 150.0f && a->speed < 0.5f && glm::length(flat(a->position) - target) < 50.0f))
            return;
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        const glm::vec2 fwd = forwardOf(a->yaw);
        // Out of the cab on the kerb side.
        int count = c.bring == construction::Crew ? (std::min(site->halfSize.x, site->halfSize.y) < 4.0f ? 2 : 3)
                    : (c.bring == construction::Pour || c.bring == construction::Lift) ? 1
                                                                                         : 0;
        static const ResponderLook looks[3] = {ResponderLook::Builder, ResponderLook::Builder2, ResponderLook::BuilderFemale};
        for (int k = 0; k < count; ++k) {
            const glm::vec2 at = flat(a->position) + fwd * (1.6f - float(k) * 0.8f) - g.out * (a->halfWidth + 0.5f);
            const ResponderLook look = looks[(k + int(c.id)) % 3];
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(look), glm::vec3(at.x, 0.0f, at.y),
                                                      a->yaw, kCityUnitBase | c.id)) {
                c.people.push_back(p->id);
                Crew::Job j;
                j.stage = c.bring == construction::Crew ? int(BuildWalk) : int(DriverOut);
                j.count = int((uint32_t(k) + c.id) % std::max<size_t>(1, site->workSpots.size()));
                c.jobs.push_back(j);
            }
        }
        return;
    }

    c.phaseTime += dt;
    glm::vec3 tPos;
    glm::quat tRot;
    truckPose(*a, tPos, tRot);
    const glm::vec2 fwd = forwardOf(a->yaw);
    const glm::vec2 cabDoor = flat(a->position) + fwd * (a->halfLength - 1.4f) - g.out * (a->halfWidth + 0.5f);
    // The lane's closed round the truck while it stands there (traffic goes round).
    {
        WorkZone z;
        z.forward = g.drive;
        z.centre = flat(a->position);
        z.halfLength = a->halfLength + (c.bring == construction::Crew ? 1.0f : 2.5f);
        z.halfWidth = 1.5f;
        m_workZones.push_back(z);
    }
    const size_t onJob = c.people.empty() ? 0 : tendCrew(c, people, flat(a->position));
    c.lostCrew = (c.people.empty() || onJob) ? 0.0f : c.lostCrew + dt;
    const bool dayOver = m_hour >= construction::ConstructionSystem::kWorkEnd || m_hour < construction::ConstructionSystem::kWorkStart;
    const bool siteGone = !site || site->stage == Stage::Done;
    const glm::vec3 siteAt = site ? glm::vec3(site->centre.x, site->baseY + 1.0f, site->centre.y) : tPos;

    auto finish = [&](bool ok) {
        if (!c.marked)
            markSite(c.site, c.bring, ok ? nullptr : "the crew couldn't do it");
        c.marked = true;
    };
    // Everyone back in the cab: then off.
    auto allIn = [&] {
        for (size_t i = 0; i < c.people.size(); ++i)
            if (Pedestrian* p = people.find(c.people[i]); p && !p->hidden)
                return false;
        return true;
    };
    auto walkBack = [&](Pedestrian& p, Crew::Job& j, int doneStage) {
        goTo(p, cabDoor, 1.4f, 0.6f);
        p.orders.hasFace = false;
        doing(p, Pedestrian::Action::None);
        if (near(p, cabDoor, 0.9f) || j.time > 60.0f) {
            p.hidden = true;
            j.stage = doneStage;
            j.time = 0.0f;
        }
    };

    switch (c.bring) {
    case construction::Crew: {
        // Builders: each to a work spot inside the fence, hammering (or down on a knee, on the
        // footings) until five.
        bool anyWorking = false;
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = people.find(c.people[i]);
            Crew::Job& j = c.jobs[i];
            if (!working(p))
                continue;
            j.time += dt;
            if ((dayOver || siteGone || c.lostCrew > 45.0f) && j.stage < BuildBack) {
                j.stage = BuildBack;
                j.time = 0.0f;
            }
            const glm::vec3 spot = site && !site->workSpots.empty() ? site->workSpots[size_t(j.count) % site->workSpots.size()] : tPos;
            switch (j.stage) {
            case BuildWalk:
                goTo(*p, flat(spot), 1.35f, 0.6f);
                p->orders.hasFace = false;
                doing(*p, Pedestrian::Action::None);
                if (p->atGoal() || (j.time > 25.0f && near(*p, flat(spot), 4.0f)) || j.time > 50.0f) {
                    j.stage = BuildWork;
                    j.time = 0.0f;
                }
                break;
            case BuildWork: {
                p->orders.hasGoal = false;
                // Facing into the lot (the work), a little round from each other.
                faceTo(*p, siteAt);
                const bool kneel = site && site->stage == Stage::Foundation && (i % 2) == 1;
                if (kneel)
                    doing(*p, Pedestrian::Action::Kneel);
                else
                    doing(*p, Pedestrian::Action::Work, motion::Activity::Hammer);
                if (j.time > 12.0f)
                    anyWorking = true;
                break;
            }
            case BuildBack: walkBack(*p, j, BuildDone); break;
            default: break;
            }
        }
        // They're at it: whatever this stage needs from the trades is seen to (every stage they're here).
        if (anyWorking && site && (site->needs & construction::Crew) && !(site->worked & construction::Crew)) {
            markSite(c.site, construction::Crew);
            m_siteAsked.erase((uint64_t(c.site) << 8) | construction::Crew);
            c.marked = true;
        }
        if (c.people.empty() && c.phaseTime > 5.0f) {
            finish(false);
            leave();
        } else if (!c.people.empty() && allIn()) {
            for (uint32_t id : c.people)
                people.remove(id);
            c.people.clear();
            c.jobs.clear();
            leave();
        }
        break;
    }
    case construction::Haul: {
        // Debris out: the excavator fills the body, bucket by bucket (stepExcavators counts them).
        // Or fill in (finishing the yard): the body tips up behind, the load slides out.
        const bool fill = c.loaded;
        bool digger = false;
        for (Excavator& e : m_excavators)
            if (e.site == c.site) {
                digger = true;
                if (!e.truck && !fill && !c.marked)
                    e.truck = c.id;
            }
        if (!c.marked) {
            if (fill) {
                if (c.phaseTime > 3.0f)
                    c.tip = approach(c.tip, 1.0f, dt / 9.0f);
                if (c.tip >= 1.0f) {
                    c.loads = 0;
                    finish(true);
                    ++m_siteLoads;
                }
            } else if (c.loads >= kTruckLoads) {
                finish(true);
                ++m_siteLoads;
            } else if (!digger && c.phaseTime > 150.0f) {
                finish(false); // (no excavator to load it)
            }
            if (!c.marked && c.phaseTime > 240.0f)
                finish(false);
        } else {
            c.tip = approach(c.tip, 0.0f, dt / 7.0f);
            if (c.tip <= 0.0f) {
                for (Excavator& e : m_excavators)
                    if (e.truck == c.id)
                        e.truck = 0;
                leave();
            }
        }
        break;
    }
    case construction::Pour: {
        // The driver walks round to the chute; the chute swings out over the forms, the drum
        // reverses and the concrete runs; then the chute's folded and he's back in the cab.
        const glm::vec2 chuteEnd = flat(a->position) - fwd * (a->halfLength + 0.6f) - g.out * 1.6f;
        bool driverAtChute = c.people.empty();
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = people.find(c.people[i]);
            Crew::Job& j = c.jobs[i];
            if (!working(p))
                continue;
            j.time += dt;
            switch (j.stage) {
            case DriverOut:
                goTo(*p, chuteEnd, 1.35f, 0.5f);
                p->orders.hasFace = false;
                doing(*p, Pedestrian::Action::None);
                if (p->atGoal() || j.time > 30.0f) {
                    j.stage = DriverWork;
                    j.time = 0.0f;
                }
                break;
            case DriverWork:
                p->orders.hasGoal = false;
                faceTo(*p, siteAt);
                doing(*p, Pedestrian::Action::Work, motion::Activity::Rake); // working the concrete down the chute
                driverAtChute = true;
                if (c.marked && c.chute <= 0.05f) {
                    j.stage = DriverBack;
                    j.time = 0.0f;
                }
                break;
            case DriverBack: walkBack(*p, j, DriverDone); break;
            default: break;
            }
        }
        if (!c.marked) {
            if (driverAtChute || c.phaseTime > 40.0f)
                c.chute = approach(c.chute, 1.0f, dt / 5.0f);
            if (c.chute >= 1.0f) {
                c.hook += dt; // (seconds pouring)
                if (c.hook > 40.0f) {
                    finish(true);
                    ++m_sitePours;
                }
            }
            if (c.phaseTime > 200.0f)
                finish(false);
        } else {
            c.chute = approach(c.chute, 0.0f, dt / 5.0f);
            if (c.chute <= 0.0f && (c.people.empty() || allIn()))
                leave();
        }
        break;
    }
    case construction::Lift: {
        // Outriggers down; the boom rises and slews round over the lot; it swings loads (trusses,
        // steel, sheathing) off the deck onto the work a few times; then all stowed and away.
        const glm::vec3 turret = tPos + tRot * glm::vec3(0.0f, 1.75f, a->halfLength - 3.85f);
        const glm::vec3 toSite = glm::inverse(tRot) * (siteAt - turret);
        const float siteSlew = std::atan2(toSite.x, toSite.z);
        const glm::vec2 signalSpot = glm::mix(flat(a->position), glm::vec2(siteAt.x, siteAt.z), 0.45f);
        bool riggerUp = false; // (no load leaves the deck without a signal person watching it)
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = people.find(c.people[i]);
            Crew::Job& j = c.jobs[i];
            if (!working(p))
                continue;
            j.time += dt;
            switch (j.stage) {
            case DriverOut:
                goTo(*p, signalSpot, 1.35f, 0.6f);
                p->orders.hasFace = false;
                doing(*p, Pedestrian::Action::None);
                if (p->atGoal() || j.time > 30.0f) {
                    j.stage = DriverWork;
                    j.time = 0.0f;
                }
                break;
            case DriverWork:
                // The rigger: hand signals to the operator, eyes on the load.
                p->orders.hasGoal = false;
                faceTo(*p, turret + tRot * glm::vec3(std::sin(c.slew) * 6.0f, 0.0f, std::cos(c.slew) * 6.0f));
                doing(*p, Pedestrian::Action::Work, motion::Activity::DirectTraffic);
                riggerUp = true;
                if (c.marked && c.rise <= 0.05f) {
                    j.stage = DriverBack;
                    j.time = 0.0f;
                }
                break;
            case DriverBack: walkBack(*p, j, DriverDone); break;
            default: break;
            }
        }
        if (!c.marked) {
            c.outriggers = approach(c.outriggers, 1.0f, dt / 4.0f);
            if (c.outriggers >= 1.0f) {
                c.rise = approach(c.rise, 1.0f, dt / 10.0f);
                // Without the rigger (knocked down, lost) the operator waits a while, then works blind.
                if (!riggerUp && c.phaseTime > 120.0f && c.phaseTime - dt <= 120.0f)
                    std::printf("[city] boom truck lifting without its rigger (not signalling after 120 s)\n");
                if (c.rise > 0.3f && (riggerUp || c.phaseTime > 120.0f)) {
                    // Round to the deck to hook on, round over the lot to set it down: a lift a cycle.
                    const bool toDeck = !c.hookLoaded;
                    const float want = toDeck ? kPi : siteSlew;
                    c.slew = approachAngle(c.slew, want, dt * 0.25f);
                    if (std::abs(wrapAngle(c.slew - want)) < 0.02f && c.rise >= 1.0f) {
                        c.hook += dt; // (dwell: hooking on or landing it)
                        if (c.hook > 4.0f) {
                            c.hook = 0.0f;
                            if (c.hookLoaded)
                                ++c.loads; // a lift set down
                            c.hookLoaded = !c.hookLoaded;
                        }
                    }
                }
            }
            if (c.loads >= 3) {
                finish(true);
                ++m_siteLifts;
            }
            // (Three lifts take ~2 min once it starts, and it can wait up to 2 min for its rigger:
            // give up only well past both, or a late rigger means the lifts never land.)
            if (c.phaseTime > 340.0f)
                finish(false);
        } else {
            c.hookLoaded = false;
            c.slew = approachAngle(c.slew, kPi, dt * 0.3f);
            if (std::abs(wrapAngle(c.slew - kPi)) < 0.05f)
                c.rise = approach(c.rise, 0.0f, dt / 8.0f);
            if (c.rise <= 0.0f)
                c.outriggers = approach(c.outriggers, 0.0f, dt / 4.0f);
            if (c.outriggers <= 0.0f && (c.people.empty() || allIn()))
                leave();
        }
        break;
    }
    default: leave(); break;
    }
    if (c.phase == Crew::Phase::Leaving) {
        // (The builders were tidied away; anyone else still out just walks off.)
        a->hold = false;
    }
    // A truck with moving parts of its own (vvslov's handed-over models): its body, drum, crane follow the crew.
    if (a && a->car && c.bring == construction::Haul) {
        a->car->jobs["hoist"] = c.tip;
        a->car->jobs["fill"] = c.loaded ? (c.marked || c.tip > 0.7f ? 0.0f : 1.0f)
                                        : std::min(1.0f, float(c.loads) / float(kTruckLoads));
    } else if (a && a->car && c.bring == construction::Pour) {
        const bool pouring = c.chute > 0.9f && !c.marked;
        a->car->jobs["chute"] = c.chute;
        a->car->jobs["drum_rpm"] = pouring ? -12.0f : 3.0f;
        if (c.marked)
            a->car->jobs["fill"] = 0.0f;
    } else if (a && a->car && c.bring == construction::Lift) {
        // (The crew's slew is truck-local radians from the nose; the turret's 0 is the boom resting back
        // over the deck, turning the other way.)
        float slew = -(c.slew - 3.14159265f) / 6.2831853f;
        slew -= std::round(slew);
        a->car->jobs["outriggers"] = c.outriggers > 0.5f ? 1.0f : 0.0f;
        a->car->jobs["boom"] = std::clamp(c.rise * 54.4f / 76.0f, 0.0f, 1.0f);
        a->car->jobs["slew"] = slew;
        a->car->jobs["reach"] = std::clamp((c.rise - 0.3f) / 0.7f, 0.0f, 1.0f) * 0.6f;
    }
}

void CityServices::stepExcavators(const World& w, TrafficSystem& traffic, float dt)
{
    const bool hours = m_hour >= construction::ConstructionSystem::kWorkStart && m_hour < construction::ConstructionSystem::kWorkEnd;
    for (Excavator& e : m_excavators) {
        e.door += std::clamp(e.doorTarget - e.door, -dt * 2.4f, dt * 2.4f); // (about 0.4 s to swing right open)
        if (e.operated || e.kept)
            continue; // exactly as the player left it (operateExcavator runs the player's)
        if (e.parked || e.site == 0) {
            settleExcavator(w, e, dt);
            continue;
        }
        const Site* s = siteById(e.site);
        // The truck it's loading, if it's still there and working.
        Crew* truckCrew = nullptr;
        glm::vec3 bedAt{0.0f};
        if (e.truck) {
            for (const auto& c : m_crews)
                if (c->id == e.truck && c->phase == Crew::Phase::Working && !c->marked)
                    truckCrew = c.get();
            if (truckCrew)
                if (TrafficAgent* a = truckOf(traffic, *truckCrew)) {
                    glm::vec3 p;
                    glm::quat r;
                    truckPose(*a, p, r);
                    bedAt = p + r * glm::vec3(0.0f, 2.6f, -1.6f);
                } else {
                    truckCrew = nullptr;
                }
            if (!truckCrew)
                e.truck = 0;
        }
        const bool dig = s && (s->needs & construction::Dig);
        const bool loading = truckCrew && truckCrew->loads < kTruckLoads;
        const bool busy = hours && (dig || loading);
        // Where the house should face: the dig, or the load's destination.
        auto faceAngle = [&](glm::vec2 at) { return wrapAngle(std::atan2(at.x - e.position.x, at.y - e.position.y) - e.yaw); };
        const glm::vec2 dumpTo = loading ? glm::vec2(bedAt.x, bedAt.z) : e.dumpAt;
        ArmPose want = kRest;
        float swingTo = e.swing;
        float phaseLen = 1.0f;
        switch (e.phase) {
        case Excavator::Phase::Idle:
            want = kRest;
            if (busy) {
                e.phase = Excavator::Phase::Reach;
                e.timer = 0.0f;
            } else {
                // Knocked off (the evening, nothing to dig): bucket down on the ground, as an operator leaves it.
                settleExcavator(w, e, dt);
                continue;
            }
            break;
        case Excavator::Phase::Reach: want = kReach; swingTo = faceAngle(e.digAt); phaseLen = 3.0f; break;
        case Excavator::Phase::Scoop: want = kScoop; swingTo = faceAngle(e.digAt); phaseLen = 2.2f; break;
        case Excavator::Phase::Lift: want = kLift; phaseLen = 2.0f; break;
        case Excavator::Phase::Swing: want = kLift; swingTo = faceAngle(dumpTo); phaseLen = 3.5f; break;
        case Excavator::Phase::Dump: want = kDump; swingTo = faceAngle(dumpTo); phaseLen = 1.6f; break;
        case Excavator::Phase::Return: want = kLift; swingTo = faceAngle(e.digAt); phaseLen = 3.0f; break;
        }
        const float armRate = dt * 0.9f;
        e.boom = approach(e.boom, want.boom, armRate);
        e.stick = approach(e.stick, want.stick, armRate * 1.3f);
        e.bucket = approach(e.bucket, want.bucket, armRate * 2.2f);
        e.swing = approachAngle(e.swing, swingTo, dt * 0.7f);
        const bool settled = std::abs(e.boom - want.boom) < 0.02f && std::abs(e.stick - want.stick) < 0.02f &&
                             std::abs(e.bucket - want.bucket) < 0.03f && std::abs(wrapAngle(e.swing - swingTo)) < 0.03f;
        e.ready = settled ? e.ready + dt : 0.0f;
        if (e.phase == Excavator::Phase::Idle)
            continue;
        e.timer += dt;
        // Each move takes its time, then the next (once the arm's got there, or a little after).
        if (!(e.timer >= phaseLen && (settled || e.timer > phaseLen + 4.0f)))
            continue;
        e.timer = 0.0f;
        switch (e.phase) {
        case Excavator::Phase::Reach: e.phase = Excavator::Phase::Scoop; break;
        case Excavator::Phase::Scoop: e.phase = Excavator::Phase::Lift; break;
        case Excavator::Phase::Lift: e.phase = Excavator::Phase::Swing; break;
        case Excavator::Phase::Swing: e.phase = Excavator::Phase::Dump; break;
        case Excavator::Phase::Dump:
            ++e.cycles;
            if (loading) {
                ++truckCrew->loads;
                ++m_bucketsDumped;
            }
            if (dig && e.cycles >= 2 && s && !(s->worked & construction::Dig)) {
                markSite(e.site, construction::Dig);
                m_siteAsked.erase((uint64_t(e.site) << 8) | construction::Dig);
            }
            e.phase = Excavator::Phase::Return;
            break;
        case Excavator::Phase::Return: e.phase = busy ? Excavator::Phase::Reach : Excavator::Phase::Idle; break;
        default: break;
        }
    }
}

} // namespace sandbox::city
