#include "story/Missions.h"
#include "roads/RoadNetwork.h"

#include "Simulation.h"
#include "World.h"
#include "WorldMeshes.h"
#include "map/MapPlaces.h"
#include "damage/Wounds.h"
#include "city/CityServices.h"
#include "city/CitySchedule.h"
#include "destruction/DestructionSystem.h"

#include <redline/Log.h>

#include <algorithm>
#include <glm/gtc/quaternion.hpp>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <sstream>

namespace sandbox::story {

namespace {
constexpr uint32_t kTailUnit = 0x7A000000u; // traffic unit ids of mission tails
}


namespace {

constexpr float kPi = 3.14159265358979f;

// A heading in a mission file (degrees, 0 = north, 90 = east) as the game's yaw (radians, 0 = +Z).
float yawFromHeading(float degrees)
{
    const float h = degrees * kPi / 180.0f;
    return std::atan2(std::sin(h), -std::cos(h));
}

std::string lower(std::string s)
{
    for (char& c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

Car* findCar(Simulation& sim, uint32_t id)
{
    if (id == 0)
        return nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

// The breakable house or walk-up (destruction/) whose lot is nearest `p`, within `reach` m: its lot's middle.
bool nearestBreakable(const World& w, glm::vec2 p, float reach, glm::vec2& out)
{
    float bestD = reach;
    bool found = false;
    const int bx0 = w.blockX(p.x - reach - 2.0f), bx1 = w.blockX(p.x + reach + 2.0f);
    const int bz0 = w.blockZ(p.y - reach - 2.0f), bz1 = w.blockZ(p.y + reach + 2.0f);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            for (const Lot& lot : plan.lots) {
                const glm::vec2 lo{lot.x0, lot.z0}, hi{lot.x1, lot.z1};
                const float d = glm::length(glm::max(glm::max(lo - p, p - hi), glm::vec2(0.0f)));
                if (d > bestD || !breakableBuilding(plan, lot, 0.0f, nullptr))
                    continue;
                bestD = d;
                out = (lo + hi) * 0.5f;
                found = true;
            }
        }
    return found;
}

float carSpeed(const Car& c) { return glm::length(c.vehicle->state().velocity); }

// A kerb spot must be on solid street, not on a slab over (or beside) a sunk
// expressway, where a car set down would drop into the trench among the
// freeway traffic. Slides along the street (within lo..hi of the start) to
// the nearest spot clear of any route; false if there's none.
bool offTrench(const World& w, glm::vec2 at, glm::vec2 dir, float lo, float hi, float& along)
{
    const auto clear = [&](glm::vec2 q) { // (the block index can miss a segment that starts next door: the dug-out ground can't lie)
        return !w.roads().onCorridor(q, 4.0f) && w.groundHeight(q) > -1.5f;
    };
    const float start = std::clamp(0.0f, lo, hi);
    for (float d = 0.0f; d <= 60.0f; d += 2.0f)
        for (float sgn : {1.0f, -1.0f}) {
            const float a = start + sgn * d;
            if (a < lo || a > hi)
                continue;
            if (clear(at + dir * (a - start))) {
                along = a;
                return true;
            }
        }
    return false;
}

// The kerb of the street nearest `p` (on p's side), and the way traffic on that side drives.
bool kerbSpot(const World& w, glm::vec2 p, glm::vec2& out, float& yaw)
{
    const glm::vec2 o = w.origin();
    const float pitch = w.pitch(), rw = w.roadWidth();
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const float kerb = rw * 0.5f - 1.75f; // the parking lane's middle
    float best = 1e9f;
    bool found = false;
    for (int lineZ : {bz, bz + 1}) { // streets along X
        if (w.roadX(bx, lineZ) != RoadKind::Street)
            continue;
        const float zc = o.y + float(lineZ) * pitch + rw * 0.5f;
        const float d = std::abs(p.y - zc);
        const float x0 = o.x + float(bx) * pitch + rw + 8.0f, x1 = o.x + float(bx + 1) * pitch - 8.0f;
        const float side = p.y >= zc ? 1.0f : -1.0f;
        float along = 0.0f;
        if (!offTrench(w, {std::clamp(p.x, x0, x1), zc + side * kerb}, {1, 0}, x0 - p.x, x1 - p.x, along))
            continue;
        if (d + std::abs(along) >= best) // (a street that needs no slide past a trench wins)
            continue;
        best = d + std::abs(along);
        found = true;
        out = {std::clamp(p.x + along, x0, x1), zc + side * kerb};
        const glm::vec2 dir = side > 0.0f ? glm::vec2(1, 0) : glm::vec2(-1, 0);
        yaw = std::atan2(dir.x, dir.y);
    }
    for (int lineX : {bx, bx + 1}) { // streets along Z
        if (w.roadZ(lineX, bz) != RoadKind::Street)
            continue;
        const float xc = o.x + float(lineX) * pitch + rw * 0.5f;
        const float d = std::abs(p.x - xc);
        const float z0 = o.y + float(bz) * pitch + rw + 8.0f, z1 = o.y + float(bz + 1) * pitch - 8.0f;
        const float side = p.x >= xc ? 1.0f : -1.0f;
        float along = 0.0f;
        if (!offTrench(w, {xc + side * kerb, std::clamp(p.y, z0, z1)}, {0, 1}, z0 - p.y, z1 - p.y, along))
            continue;
        if (d + std::abs(along) >= best) // (a street that needs no slide past a trench wins)
            continue;
        best = d + std::abs(along);
        found = true;
        out = {xc + side * kerb, std::clamp(p.y + along, z0, z1)};
        const glm::vec2 dir = side < 0.0f ? glm::vec2(0, 1) : glm::vec2(0, -1);
        yaw = std::atan2(dir.x, dir.y);
    }
    return found;
}

// Strangers' names (fares, skips): a first and a last, mixed each run.
// Strangers' first names, by the voice they're given (so the name, the
// voice and the look agree: a woman's voice gets a woman's name and look).
const char* const kWomenNames[] = {"Dana", "Lupe", "Bernadette", "Keisha", "Imani", "Rosalind", "Paulina", "Halina",
                                   "Margo", "Wanda", "Shonda", "Bev", "Yolanda", "Agnieszka", "Trinh", "Maribel",
                                   "Colleen", "Fatima", "Renata", "Darlene"};
const char* const kMenNames[] = {"Marcus", "Vince", "Stan", "Gus", "Andre", "Frankie", "Desmond", "Tito", "Elijah",
                                 "Rocco", "Ignacio", "Lamar", "Casimir", "Duc", "Earl", "Hector", "Sal", "Omar",
                                 "Walt", "Jerome"};
// Voices a stranger can get at random (MissionScript.h: 0 older man, 3 woman,
// 4 deeper young man, 5 old man, 6 lighter woman; never Teo's or Roz's).
const int kStrangerVoices[] = {0, 3, 4, 5, 6};
bool womanVoice(int v) { return v == 2 || v == 3 || v == 6; }
const char* const kLastNames[] = {"Kowalski", "Okafor", "Delgado", "Brennan", "Nguyen", "Pulaski", "Washington",
                                  "Moretti", "Haddad", "Szymanski", "Reyes", "O'Malley", "Petrakis", "Lindqvist",
                                  "Abernathy", "Castellano", "Dvorak", "Fairweather", "Gutierrez", "Mahoney"};

} // namespace

// A cast member out in the world, or riding along.
struct MissionSystem::Actor {
    enum class State { Gone, Standing, WalkingToCar, InCar, WalkingAway, Fleeing, Fighting, Escorted };
    std::string cast;
    int look = 0;
    State state = State::Gone;
    uint32_t ped = 0;
    std::string car;     // the car they're in or getting into
    glm::vec2 goal{0.0f};
    float timer = 0.0f;
    glm::vec3 lastPos{0.0f};
    float lastYaw = 0.0f;
};

struct MissionSystem::Snapshot {
    struct CarSnap {
        std::string name;
        int model = 0;
        uint32_t paint = 0;
        glm::vec3 pos{0.0f};
        float yaw = 0.0f;
    };
    struct ActorSnap {
        std::string name;
        int look = 0;
        Actor::State state = Actor::State::Gone;
        glm::vec3 pos{0.0f};
        float yaw = 0.0f;
        std::string car;
    };
    int pc = 0;
    StoryState story;
    bool timerOn = false;
    float timerLeft = 0.0f;
    std::string timerLabel;
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;
    std::string inCar;
    std::vector<CarSnap> cars;
    std::vector<ActorSnap> actors;
    std::vector<Failure> failures;
    std::string objective;
    int reward = 0;
};

MissionSystem::MissionSystem(const World& world) : m_world(world)
{
    m_rng.seed(std::random_device{}()); // a new restaurant and a new stranger each session (tests call seed())
    const map::MapPlaces places(world);
    for (const map::MapPlace& p : places.all()) {
        if (p.name.empty())
            continue;
        PlaceRef r{p.name, p.type, int(p.category), p.position};
        m_placeList.push_back(r);
        if (!m_mapPlaces.count(lower(p.name)))
            m_mapPlaces[lower(p.name)] = r;
    }
}

MissionSystem::~MissionSystem() = default;

void MissionSystem::load(const std::string& folder)
{
    m_mission = -1;
    m_errors.clear();
    m_missions = loadMissions(folder, m_errors);
    for (Mission& m : m_missions)
        resolveMarkers(m);
    for (const std::string& e : m_errors)
        redline::log::warn("Mission file: " + e);
    redline::log::info("Missions: " + std::to_string(m_missions.size()) + " loaded from " + folder);
}

void MissionSystem::loadText(const std::string& text, const std::string& name)
{
    Mission m;
    if (parseMission(text, name, m, m_errors)) {
        resolveMarkers(m);
        for (Mission& old : m_missions)
            if (old.id == m.id) {
                old = std::move(m);
                return;
            }
        m_missions.push_back(std::move(m));
    }
}

int MissionSystem::find(const std::string& id) const
{
    for (size_t i = 0; i < m_missions.size(); ++i)
        if (m_missions[i].id == id)
            return int(i);
    return -1;
}

void MissionSystem::resolveMarkers(Mission& m)
{
    glm::vec3 eye, look;
    m_world.findSpawn(eye, look);
    for (int pass = 0; pass < 8; ++pass) {
        bool left = false;
        for (Marker& k : m.markers) {
            if (k.resolved && !k.kerb)
                continue;
            if (!k.resolved) {
                if (k.category >= 0) {
                    continue; // random: rolled when the mission starts (rollRandom)
                } else if (!k.place.empty()) {
                    auto it = m_mapPlaces.find(lower(k.place));
                    if (it == m_mapPlaces.end()) // a close enough name will do ("Crook County Jail" ~ "crook county jail")
                        for (auto i = m_mapPlaces.begin(); i != m_mapPlaces.end(); ++i)
                            if (i->first.find(lower(k.place)) != std::string::npos) {
                                it = i;
                                break;
                            }
                    if (it == m_mapPlaces.end()) {
                        m_errors.push_back(m.file + ": no place on the map called \"" + k.place + "\"");
                        k.at = {eye.x, eye.z};
                    } else {
                        k.at = it->second.at + k.offset;
                        k.name = it->second.name;
                        if (k.building > 0.0f && !nearestBreakable(m_world, k.at, k.building, k.at))
                            m_errors.push_back(m.file + ": no house or walk-up that can burn within " +
                                               std::to_string(int(k.building)) + " m of \"" + k.place + "\"");
                    }
                    k.resolved = true;
                } else if (!k.near.empty()) {
                    const Marker* other = m.marker(k.near);
                    if (!other) {
                        k.resolved = true;
                        continue;
                    }
                    if (!other->resolved || other->kerb) {
                        left = other->category < 0 || other->resolved; // (a random one waits for its roll)
                        continue;
                    }
                    // By a kerb: the offset is along the traffic (x) and toward the pavement (z).
                    const float yaw = other->kerbYaw;
                    if (other->hasKerb) {
                        const glm::vec2 fwd(std::sin(yaw), std::cos(yaw));
                        const glm::vec2 right(-fwd.y, fwd.x);
                        k.at = other->at + fwd * k.offset.x + right * k.offset.y;
                        k.kerbYaw = yaw;
                        k.hasKerb = true;
                    } else {
                        k.at = other->at + k.offset;
                    }
                    k.resolved = true;
                }
            }
            if (k.kerb) {
                glm::vec2 spot;
                float yaw = 0.0f;
                if (kerbSpot(m_world, k.at, spot, yaw)) {
                    k.at = spot;
                    k.kerbYaw = yaw;
                    k.hasKerb = true;
                }
                k.kerb = false; // done
            }
        }
        if (!left)
            break;
    }
}

glm::vec2 MissionSystem::markerPosition(const Mission& m, const std::string& id) const
{
    const Marker* k = m.marker(id);
    return k ? k->at : glm::vec2(0.0f);
}

float MissionSystem::markerYaw(const Mission& m, const std::string& id) const
{
    const Marker* k = m.marker(id);
    return k ? k->kerbYaw : 0.0f;
}

void MissionSystem::rollRandom(Simulation& sim, Mission& m)
{
    rollRandom(sim, m, m_castNames, m_castVoices);
}

bool MissionSystem::preview(Simulation& sim, const std::string& id, RolledRun& out)
{
    const int i = find(id);
    if (i < 0)
        return false;
    Mission copy = m_missions[size_t(i)];
    out = RolledRun{};
    out.mission = id;
    rollRandom(sim, copy, out.names, out.voices);
    out.markers = copy.markers;
    return true;
}

bool MissionSystem::start(Simulation& sim, StoryState& story, const RolledRun& run)
{
    const int i = find(run.mission);
    if (i < 0)
        return false;
    if (m_mission >= 0)
        abandon(sim, story);
    m_pinned = &run;
    begin(sim, story, i);
    m_pinned = nullptr;
    return true;
}

void MissionSystem::rollRandom(Simulation& sim, Mission& m, std::map<std::string, std::string>& names,
                               std::map<std::string, int>& voices)
{
    names.clear();
    voices.clear();
    for (const CastMember& c : m.cast) {
        if (c.voice < 0)
            voices[c.id] = kStrangerVoices[m_rng() % std::size(kStrangerVoices)];
        const int voice = c.voice < 0 ? voices[c.id] : c.voice;
        if (c.randomName)
            names[c.id] = std::string(womanVoice(voice) ? kWomenNames[m_rng() % std::size(kWomenNames)]
                                                        : kMenNames[m_rng() % std::size(kMenNames)]) +
                          " " + kLastNames[m_rng() % std::size(kLastNames)];
    }
    // The random markers, and every marker placed near one, are worked out again.
    std::set<std::string> rolled;
    for (Marker& k : m.markers)
        if (k.category >= 0) {
            k.resolved = false;
            rolled.insert(k.id);
        }
    if (rolled.empty())
        return;
    for (bool more = true; more;) {
        more = false;
        for (Marker& k : m.markers)
            if (!k.near.empty() && rolled.count(k.near) && !rolled.count(k.id)) {
                rolled.insert(k.id);
                k.resolved = false;
                k.kerb = k.wantKerb;
                more = true;
            }
    }
    const glm::vec3 me = playerAt(sim);
    std::vector<glm::vec2> taken;
    for (Marker& k : m.markers) {
        if (k.category < 0)
            continue;
        glm::vec2 from(me.x, me.z);
        if (k.from != "teo")
            if (const Marker* o = m.marker(k.from); o && o->resolved)
                from = o->at;
        const std::string type = lower(k.type);
        std::vector<const PlaceRef*> fits, inRange;
        for (const PlaceRef& p : m_placeList) {
            if (p.category != k.category || (!type.empty() && lower(p.type).find(type) == std::string::npos &&
                                              lower(p.name).find(type) == std::string::npos))
                continue;
            bool near = false;
            for (glm::vec2 t : taken)
                near = near || glm::length(t - p.at) < 40.0f;
            if (near)
                continue;
            // On dry land, and by a street when it's a kerb marker (not out on a pier or in the lake).
            glm::vec2 spot;
            float spotYaw = 0.0f;
            if (m_world.groundHeight(p.at) < -0.5f || (k.wantKerb && (!kerbSpot(m_world, p.at, spot, spotYaw) ||
                                                                      glm::length(spot - p.at) > 60.0f ||
                                                                      m_world.groundHeight(spot) < -0.5f)))
                continue;
            fits.push_back(&p);
            const float d = glm::length(p.at - from);
            if (d >= k.minDist && d <= k.maxDist)
                inRange.push_back(&p);
        }
        const PlaceRef* pick = nullptr;
        if (!inRange.empty()) {
            pick = inRange[m_rng() % inRange.size()];
        } else { // nothing in range: the one closest to it
            const float want = std::min(k.maxDist, std::max(k.minDist, 1.0f));
            float best = 1e30f;
            for (const PlaceRef* p : fits) {
                const float e = std::abs(glm::length(p->at - from) - want);
                if (e < best) {
                    best = e;
                    pick = p;
                }
            }
        }
        if (pick) {
            k.at = pick->at;
            k.name = pick->name;
            redline::log::info("Mission " + m.id + ": " + k.id + " is " + pick->name + " (" + std::to_string(int(pick->at.x)) + ", " +
                               std::to_string(int(pick->at.y)) + ")");
        } else {
            k.at = from;
            k.name = "there";
            m_errors.push_back(m.file + ": no place for the random marker \"" + k.id + "\"");
        }
        k.resolved = true;
        k.kerb = k.wantKerb;
        taken.push_back(k.at);
    }
    resolveMarkers(m);
}

std::string MissionSystem::castName(const std::string& id) const
{
    if (const auto it = m_castNames.find(id); it != m_castNames.end())
        return it->second;
    const Mission* m = current();
    const CastMember* c = m ? m->member(id) : nullptr;
    return c ? c->name : id;
}

std::string MissionSystem::fill(const std::string& text) const
{
    const Mission* m = current();
    if (!m || text.find('{') == std::string::npos)
        return text;
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        const size_t open = text.find('{', i);
        const size_t close = open == std::string::npos ? std::string::npos : text.find('}', open);
        if (close == std::string::npos) {
            out += text.substr(i);
            break;
        }
        out += text.substr(i, open - i);
        const std::string key = text.substr(open + 1, close - open - 1);
        std::string value = "{" + key + "}";
        if (m->member(key)) {
            value = castName(key);
        } else {
            const Marker* k = m->marker(key);
            for (int hops = 0; k && k->name.empty() && !k->near.empty() && hops < 8; ++hops)
                k = m->marker(k->near);
            if (k && !k->name.empty())
                value = k->name;
            else if (auto w = m_words.find(key); w != m_words.end())
                value = w->second;
            else if (auto d = m->words.find(key); d != m->words.end())
                value = d->second;
        }
        out += value;
        i = close + 1;
    }
    return out;
}

Car* MissionSystem::jobCar(Simulation& sim, const std::string& name)
{
    if (name != "any")
        return findCar(sim, carId(name));
    if (const Car* c = sim.playerCar())
        return findCar(sim, c->id);
    return findCar(sim, m_lastCar);
}

void MissionSystem::autopilot(Simulation& sim, MissionInput& in, int answer)
{
    const Mission* m = current();
    if (!m || m_failed || m_pc < 0 || m_pc >= int(m->steps.size()))
        return;
    const Step& s = m->steps[size_t(m_pc)];
    // A watchful player (answer 1) spots any car following him; the others never look back.
    // (The autopilot jumps from place to place, so a tail can't keep up to be looked at.)
    if (answer == 1)
        for (auto& [name, t] : m_tails)
            if (!t.spotted) {
                t.spotted = true; // (stepTails writes spotted.<car>)
                redline::log::info("Mission " + m->id + ": Teo spotted the tail (" + name + ") [autopilot]");
            }
    if (m_stepTime < 1.5f && s.op != Op::Choice && s.op != Op::LoseCops)
        return; // a moment on each objective, as a player would take
    auto moveCar = [&](Car& car, glm::vec2 at, float yaw) {
        // Parked cars standing there make way (teleporting into one would wreck both).
        std::vector<Car*> inTheWay;
        for (const auto& c : sim.cars().cars())
            if (c.get() != &car && !c->driven && !c->keep && c.get() != sim.playerCar() &&
                glm::length(glm::vec2(c->current.position.x - at.x, c->current.position.z - at.y)) < 7.0f)
                inTheWay.push_back(c.get());
        for (Car* c : inTheWay)
            sim.cars().remove(c);
        const float ground = m_world.groundHeight(at);
        sim.dropPlayerAt(at.x, at.y, yaw); // loads the collision there first
        car.vehicle->teleport({at.x, std::max(ground, 0.0f) + 0.9f, at.y}, glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
        sim.putPlayerInCar(car);
    };
    switch (s.op) {
    case Op::Ram:
        if (auto it = m_tails.find(s.a); it != m_tails.end() && !it->second.rammed) {
            it->second.rammed = true; // (the autopilot can't aim a car: as if it hit)
            redline::log::info("Mission " + m->id + ": rammed the tail (" + s.a + ") [autopilot]");
        }
        break;
    case Op::Enter:
        if (s.a == "any") {
            if (!sim.playerCar()) {
                const float y = sim.player().yaw();
                const glm::vec3 p = sim.player().feet() + glm::vec3(std::cos(y), 0.0f, -std::sin(y)) * 4.0f;
                if (Car* c = sim.spawnCar(0, 1, p, y))
                    sim.putPlayerInCar(*c);
            }
        } else if (Car* c = findCar(sim, carId(s.a))) {
            sim.putPlayerInCar(*c);
        }
        break;
    case Op::Reach: {
        const glm::vec2 p = markerPosition(*m, s.a);
        const glm::vec3 me = playerAt(sim);
        if (glm::length(glm::vec2(me.x, me.z) - p) > s.x * 0.5f) {
            Car* c = sim.playerCar() ? findCar(sim, sim.playerCar()->id) : nullptr;
            if (s.b == "in")
                c = findCar(sim, carId(s.c));
            glm::vec2 lane = p; // a kerb marker is in the parking lane: pull up in the traffic lane beside it
            if (const Marker* k = m->marker(s.a); k && k->hasKerb) {
                const glm::vec2 fwd(std::sin(k->kerbYaw), std::cos(k->kerbYaw));
                lane -= glm::vec2(-fwd.y, fwd.x) * 3.5f;
            }
            if (c && s.b != "on_foot")
                moveCar(*c, lane, markerYaw(*m, s.a));
            else
                sim.dropPlayerAt(p.x, p.y, 0.0f);
        }
        break;
    }
    case Op::Catch: {
        if (const Pedestrian* p = actorId(s.a) ? sim.pedestrians().find(actorId(s.a)) : nullptr) {
            const glm::vec3 me = sim.player().feet();
            if (sim.playerCar() || glm::length(glm::vec2(me.x - p->position.x, me.z - p->position.z)) > 1.2f)
                sim.dropPlayerAt(p->position.x + 0.8f, p->position.z, 0.0f);
        }
        break;
    }
    case Op::Pickup: {
        const uint32_t ped = actorId(s.a);
        Car* c = jobCar(sim, s.b);
        if (!c && s.b == "any") { // on foot with no car of his own: one turns up
            const float y = sim.player().yaw();
            const glm::vec3 p = sim.player().feet() + glm::vec3(std::cos(y), 0.0f, -std::sin(y)) * 4.0f;
            if (Car* fresh = sim.spawnCar(0, 1, p, y)) {
                sim.putPlayerInCar(*fresh);
                c = fresh;
            }
        }
        if (ped && c) {
            if (const Pedestrian* p = sim.pedestrians().find(ped)) {
                const glm::vec2 at(p->position.x, p->position.z);
                const glm::vec3 cp = c->current.position;
                const glm::vec2 from(cp.x, cp.z);
                if (glm::length(from - at) > 10.0f || sim.playerCar() != c) {
                    const glm::vec2 away = glm::length(from - at) > 0.1f ? glm::normalize(from - at) : glm::vec2(1.0f, 0.0f);
                    moveCar(*c, at + away * 5.0f, std::atan2(away.y, -away.x));
                }
            }
        }
        break;
    }
    case Op::Sell: { // pull up at the kerb of a block and let the line come; after a while, the next block
        Car* truck = jobCar(sim, s.a);
        if (!truck)
            break;
        const city::Crew* mine = sim.city().playerIceCream();
        const bool selling = sim.playerCar() == truck && mine && mine->selling;
        if (m_stepTime < m_autoMoved) // (a new step)
            m_autoMoved = -1e9f;
        if (m_stepTime - m_autoMoved < (selling ? 150.0f : 4.0f))
            break;
        m_autoMoved = m_stepTime;
        const glm::vec3 p3 = sim.playerCar() == truck ? truck->current.position : sim.player().feet();
        const glm::vec2 p(p3.x, p3.z);
        const int bx = m_world.blockX(p.x), bz = m_world.blockZ(p.y);
        float best = 1e9f;
        city::FaceGeometry pick;
        city::Face pickFace;
        bool found = false;
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                for (int side = 0; side < 4; ++side) {
                    const city::Face f{bx + dx, bz + dz, side};
                    if (m_autoFaces.count(city::faceKey(f)))
                        continue;
                    const city::FaceGeometry fg = city::faceGeometry(m_world, f);
                    if (!fg.street || fg.length() < 30.0f)
                        continue;
                    const glm::vec2 mid = fg.lane(fg.length() * 0.5f);
                    const float d = glm::length(mid - p);
                    // Not on top of another car (an earlier shift's truck left at that kerb, a parked car):
                    // dropped into it the truck shudders and never settles to open the window.
                    bool taken = false;
                    for (const auto& other : sim.cars().cars())
                        taken = taken || (other.get() != truck &&
                                          glm::length(glm::vec2(other->current.position.x, other->current.position.z) - mid) < 9.0f);
                    if (taken)
                        continue;
                    if (d > 25.0f && d < best) { // (a different block from the last)
                        best = d;
                        pick = fg;
                        found = true;
                        pickFace = f;
                    }
                }
        if (!found)
            break;
        m_autoFaces.insert(city::faceKey(pickFace));
        moveCar(*truck, pick.lane(pick.length() * 0.5f), std::atan2(pick.drive.x, pick.drive.y));
        break;
    }
    case Op::Plow: { // work the faces round a block and the next, blade down, at plowing speed
        Car* truck = jobCar(sim, s.a);
        if (!truck)
            break;
        const glm::vec3 p3 = truck->current.position;
        const glm::vec2 p(p3.x, p3.z);
        city::Face face;
        const bool onFace = sim.playerCar() == truck && city::faceAt(m_world, p, face, m_world.roadWidth() * 0.5f + 0.3f) &&
                            m_autoFaces.count(city::faceKey(face)) == 0;
        city::FaceGeometry g;
        float along = 0.0f;
        if (onFace) {
            g = city::faceGeometry(m_world, face);
            along = glm::dot(p - g.from, g.drive);
        }
        if (!onFace || along > g.length() - 3.0f) {
            if (onFace)
                m_autoFaces.insert(city::faceKey(face));
            // The next street face: the nearest one not done yet, round this block or its neighbours.
            const int bx = m_world.blockX(p.x), bz = m_world.blockZ(p.y);
            float best = 1e9f;
            city::Face next;
            bool found = false;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    for (int side = 0; side < 4; ++side) {
                        const city::Face f{bx + dx, bz + dz, side};
                        if (m_autoFaces.count(city::faceKey(f)))
                            continue;
                        const city::FaceGeometry fg = city::faceGeometry(m_world, f);
                        if (!fg.street || fg.length() < 20.0f)
                            continue;
                        const float d = glm::length(fg.lane(2.0f) - p);
                        if (d < best) {
                            best = d;
                            next = f;
                            found = true;
                        }
                    }
            if (!found)
                break;
            const city::FaceGeometry ng = city::faceGeometry(m_world, next);
            moveCar(*truck, ng.lane(1.0f), std::atan2(ng.drive.x, ng.drive.y));
            break;
        }
        // Along the lane at ~18 mph (the city's trucks work at 15-20).
        const glm::vec2 to = g.lane(along + 8.0f * Simulation::kStep);
        { // a player steers round what's parked in the lane; the autopilot can't, so it makes way
            std::vector<Car*> inTheWay;
            for (const auto& c : sim.cars().cars())
                if (c.get() != truck && !c->keep && !c->driven &&
                    glm::length(glm::vec2(c->current.position.x - to.x, c->current.position.z - to.y)) < 9.0f)
                    inTheWay.push_back(c.get());
            for (Car* c : inTheWay)
                sim.cars().remove(c);
        }
        const float ground = m_world.groundHeight(to);
        truck->vehicle->teleport({to.x, std::max(ground, 0.0f) + 0.9f, to.y},
                                 glm::angleAxis(std::atan2(g.drive.x, g.drive.y), glm::vec3(0, 1, 0)));
        break;
    }
    case Op::Hit: { // walk up and do it (answer 2: with a car, so it looks like an accident)
        if (Pedestrian* p = actorId(s.a) ? sim.pedestrians().find(actorId(s.a)) : nullptr) {
            sim.dropPlayerAt(p->position.x + 1.0f, p->position.z, 0.0f);
            p->wounds.dead = true;
            p->wounds.causeOfDeath = answer == 2 ? damage::Cause::Vehicle : damage::Cause::Bullet;
        }
        break;
    }
    case Op::Winch: { // back the deck up to the car, as a driver would
        Car* target = findCar(sim, carId(s.a));
        Car* truck = jobCar(sim, s.b);
        if (target && truck) {
            const glm::vec3 tp = target->current.position;
            const glm::vec3 fwd = target->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            const float half = sim.carModels()[size_t(truck->model)].halfExtents.z;
            const glm::vec2 ahead(tp.x + fwd.x * (half + 3.2f), tp.z + fwd.z * (half + 3.2f));
            const glm::vec3 tail = truck->current.position +
                                   truck->current.rotation * glm::vec3(0.0f, 0.0f, -half);
            if (glm::length(glm::vec2(tail.x - tp.x, tail.z - tp.z)) > 6.0f || sim.playerCar() != truck)
                moveCar(*truck, ahead, std::atan2(fwd.x, fwd.z)); // facing away, deck toward its nose
        }
        break;
    }
    case Op::Choice: in.choose = answer; break;
    case Op::LoseCops:
        if (m_stepTime > 3.0f)
            sim.setWanted(0);
        break;
    default: break;
    }
}

std::vector<int> MissionSystem::available(const StoryState& story) const
{
    std::vector<int> out;
    std::vector<std::string> beatsTaken;
    for (size_t i = 0; i < m_missions.size(); ++i) {
        const Mission& m = m_missions[i];
        const std::string beat = m.variantOf.empty() ? m.id : m.variantOf;
        // A beat with variants: done when any of them is.
        bool beatDone = false;
        for (const Mission& o : m_missions)
            if ((o.variantOf.empty() ? o.id : o.variantOf) == beat && story.get("done." + o.id))
                beatDone = true;
        if (beatDone && !m.repeatable)
            continue;
        if (!story.test(m.condition))
            continue;
        if (std::find(beatsTaken.begin(), beatsTaken.end(), beat) != beatsTaken.end())
            continue;
        beatsTaken.push_back(beat);
        out.push_back(int(i));
    }
    return out;
}

std::vector<int> MissionSystem::phoneJobs(const StoryState& story) const
{
    std::vector<int> out;
    for (int i : available(story))
        if (!m_missions[size_t(i)].app.empty())
            out.push_back(i);
    return out;
}

glm::vec3 MissionSystem::playerAt(const Simulation& sim) const
{
    return sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
}

uint32_t MissionSystem::carId(const std::string& name) const
{
    const auto it = m_cars.find(name);
    return it == m_cars.end() ? 0u : it->second;
}

uint32_t MissionSystem::actorId(const std::string& name) const
{
    const auto it = m_actors.find(name);
    return it == m_actors.end() ? 0u : it->second->ped;
}

bool MissionSystem::actorInCar(const std::string& name) const
{
    const auto it = m_actors.find(name);
    return it != m_actors.end() && it->second->state == Actor::State::InCar;
}

int MissionSystem::stepLine() const
{
    const Mission* m = current();
    if (!m || m_pc < 0 || m_pc >= int(m->steps.size()))
        return 0;
    return m->steps[size_t(m_pc)].line;
}

std::vector<SpokenLine> MissionSystem::takeLines()
{
    std::vector<SpokenLine> out;
    out.swap(m_said);
    return out;
}

std::vector<SpokenLine> MissionSystem::allLines(const std::string& id) const
{
    std::vector<SpokenLine> out;
    const int i = find(id);
    if (i < 0)
        return out;
    const Mission& m = m_missions[size_t(i)];
    for (const Step& s : m.steps)
        if (s.op == Op::Say)
            if (const CastMember* c = m.member(s.a)) {
                SpokenLine l;
                l.who = castName(c->id);
                l.text = fill(s.text);
                l.voice = c->voice;
                l.phone = s.flag;
                out.push_back(l);
            }
    return out;
}

void MissionSystem::say(const std::string& who, const std::string& text, bool phone)
{
    const Mission* m = current();
    const CastMember* c = m ? m->member(who) : nullptr;
    SpokenLine l;
    l.who = castName(who);
    l.cast = who;
    l.voice = c ? c->voice : 0;
    if (const auto v = m_castVoices.find(who); v != m_castVoices.end())
        l.voice = v->second;
    l.text = fill(text);
    l.phone = phone;
    int words = 1;
    for (char ch : text)
        words += ch == ' ';
    l.duration = std::max(1.8f, 0.9f + float(words) * 0.36f);
    m_talk.push_back(l);
}

void MissionSystem::setBanner(const std::string& big, const std::string& small, bool good)
{
    m_banner = big;
    m_bannerSub = small;
    m_bannerAge = 0.0f;
    m_bannerGood = good;
}

uint32_t MissionSystem::spawnCar(Simulation& sim, int model, uint32_t paint, glm::vec2 at, float yaw)
{
    const int models = int(sim.carModels().size());
    if (models <= 0)
        return 0;
    // A parked car already standing there makes way (two cars in one spot would fly apart).
    std::vector<Car*> inTheWay;
    for (const auto& c : sim.cars().cars())
        if (!c->driven && !c->keep && !c->traffic && c.get() != sim.playerCar() &&
            glm::length(glm::vec2(c->current.position.x - at.x, c->current.position.z - at.y)) < 6.0f)
            inTheWay.push_back(c.get());
    for (Car* c : inTheWay)
        sim.cars().remove(c);
    const float ground = m_world.groundHeight(at);
    Car* car = sim.spawnCar(std::clamp(model, 0, models - 1), paint, {at.x, std::max(ground, 0.0f) + 1.0f, at.y}, yaw);
    if (!car)
        return 0;
    car->keep = true;
    return car->id;
}

void MissionSystem::putIn(Simulation& sim, uint32_t id)
{
    if (Car* c = findCar(sim, id))
        sim.putPlayerInCar(*c);
}

void MissionSystem::goToStart(Simulation& sim, const std::string& id) const
{
    const int i = find(id);
    if (i < 0 || m_missions[size_t(i)].startMarker.empty())
        return;
    const Mission& m = m_missions[size_t(i)];
    const Marker* k = m.marker(m.startMarker);
    if (!k || !k->resolved)
        return;
    glm::vec2 p = k->at;
    float yaw = 0.0f;
    if (k->hasKerb) { // on the pavement, facing the street
        const glm::vec2 fwd(std::sin(k->kerbYaw), std::cos(k->kerbYaw));
        const glm::vec2 right(-fwd.y, fwd.x);
        p += right * 3.5f;
        yaw = std::atan2(-right.x, -right.y);
    }
    sim.dropPlayerAt(p.x, p.y, yaw);
}

bool MissionSystem::start(Simulation& sim, StoryState& story, const std::string& id)
{
    const int i = find(id);
    if (i < 0)
        return false;
    if (m_mission >= 0)
        abandon(sim, story);
    begin(sim, story, i);
    return true;
}

void MissionSystem::begin(Simulation& sim, StoryState& story, int index)
{
    m_mission = index;
    m_pc = 0;
    m_plowBase = -1;
    m_autoFaces.clear();
    m_stepTime = 0.0f;
    m_phase = 0;
    m_failed = m_passed = false;
    m_failures.clear();
    m_objective.clear();
    m_hint.clear();
    m_talk.clear();
    m_lineActive = false;
    m_choice = ChoiceView();
    m_runTime = 0.0f;
    m_timerOn = false;
    m_borrowed.clear();
    {
        Mission& mm = m_missions[size_t(index)];
        // A job played again starts clean: last run's rolls, catches and answers go.
        story.erasePrefix("roll." + mm.id + ".");
        story.erasePrefix("caught." + mm.id + ".");
        if (mm.repeatable)
            story.erasePrefix("choice." + mm.id + ".");
        for (const std::string& k : m_pinnedFlags) // the last file's flags (skip.fee...) don't leak into this run
            story.erase(k);
        m_pinnedFlags.clear();
        if (m_pinned && m_pinned->mission == mm.id) {
            // A run rolled ahead (a gig offer): the same places, names and voices.
            for (Marker& k : mm.markers)
                if (const Marker* r = m_pinned->marker(k.id))
                    k = *r;
            m_castNames = m_pinned->names;
            m_castVoices = m_pinned->voices;
            m_castLooks = m_pinned->looks;
            m_words = m_pinned->words;
            for (const auto& [k, v] : m_pinned->flags) {
                story.set(k, v);
                m_pinnedFlags.push_back(k);
            }
        } else {
            m_castLooks.clear();
            m_words.clear();
            rollRandom(sim, mm);
        }
    }
    takeSnapshot(sim, story, 0);
    m_startState = std::move(m_checkpoint);
    takeSnapshot(sim, story, 0);
    const Mission& m = m_missions[size_t(index)];
    setBanner(m.title, m.kind == MissionKind::Story && m.act > 0 ? "ACT " + std::to_string(m.act) : kindName(m.kind), true);
    redline::log::info("Mission started: " + m.title);
}

void MissionSystem::cleanup(Simulation& sim)
{
    for (auto& [name, a] : m_actors)
        if (a->ped)
            sim.pedestrians().remove(a->ped);
    m_actors.clear();
    for (auto& [name, id] : m_cars)
        if (Car* c = findCar(sim, id)) {
            if (sim.playerCar() == c || m_borrowed.count(name))
                c->keep = false; // Teo keeps driving it (or it was his to begin with)
            else
                sim.cars().remove(c);
        }
    m_cars.clear();
    m_borrowed.clear();
    dropTails(sim);
    m_timerOn = false;
}

void MissionSystem::abandon(Simulation& sim, StoryState& story)
{
    if (m_mission < 0)
        return;
    if (finished)
        finished(m_missions[size_t(m_mission)], false);
    if (m_startState)
        story = m_startState->story;
    cleanup(sim);
    m_mission = -1;
    m_failed = false;
    m_talk.clear();
    m_lineActive = false;
    m_choice = ChoiceView();
    m_objective.clear();
    m_hint.clear();
    m_fadeTarget = 0.0f;
    m_letterboxTarget = 0.0f;
    m_cutsceneTitle.clear();
    endShots();
    m_blips.clear();
}

void MissionSystem::takeSnapshot(Simulation& sim, const StoryState& story, int pc)
{
    auto s = std::make_unique<Snapshot>();
    s->pc = pc;
    s->story = story;
    s->pos = sim.player().feet();
    s->yaw = sim.player().yaw();
    if (const Car* pc2 = sim.playerCar()) {
        const glm::vec3 fwd = pc2->current.rotation * glm::vec3(0, 0, 1);
        s->yaw = std::atan2(fwd.x, fwd.z);
        s->pos = pc2->current.position;
        for (const auto& [name, id] : m_cars)
            if (id == pc2->id)
                s->inCar = name;
    }
    for (const auto& [name, id] : m_cars)
        if (Car* c = m_borrowed.count(name) ? nullptr : findCar(sim, id)) {
            const glm::vec3 fwd = c->current.rotation * glm::vec3(0, 0, 1);
            s->cars.push_back({name, c->model, c->paintPick, c->current.position, std::atan2(fwd.x, fwd.z)});
        }
    for (const auto& [name, a] : m_actors) {
        Snapshot::ActorSnap as;
        as.name = name;
        as.look = a->look;
        as.state = a->state == Actor::State::WalkingToCar || a->state == Actor::State::Fleeing ||
                           a->state == Actor::State::Fighting || a->state == Actor::State::Escorted
                       ? Actor::State::Standing
                 : a->state == Actor::State::WalkingAway ? Actor::State::Gone : a->state;
        as.pos = a->lastPos;
        as.yaw = a->lastYaw;
        as.car = a->car;
        if (const Pedestrian* p = a->ped ? sim.pedestrians().find(a->ped) : nullptr) {
            as.pos = p->position;
            as.yaw = p->yaw;
        }
        s->actors.push_back(as);
    }
    s->failures = m_failures;
    s->objective = m_objective;
    s->timerOn = m_timerOn;
    s->timerLeft = m_timerLeft;
    s->timerLabel = m_timerLabel;
    m_checkpoint = std::move(s);
}

void MissionSystem::restore(Simulation& sim, StoryState& story, const Snapshot& s)
{
    cleanup(sim);
    sim.setWanted(0);
    story = s.story;
    for (const Snapshot::CarSnap& c : s.cars) {
        Car* car = sim.spawnCar(c.model, c.paint, c.pos + glm::vec3(0, 0.6f, 0), c.yaw);
        if (car) {
            car->keep = true;
            m_cars[c.name] = car->id;
        }
    }
    for (const Snapshot::ActorSnap& as : s.actors) {
        auto a = std::make_unique<Actor>();
        a->cast = as.name;
        a->look = as.look;
        a->state = as.state;
        a->car = as.car;
        a->lastPos = as.pos;
        a->lastYaw = as.yaw;
        if (a->state == Actor::State::Fleeing || a->state == Actor::State::Fighting)
            a->state = Actor::State::Standing;
        if (a->state == Actor::State::Standing) {
            a->ped = sim.pedestrians().spawnStaff(as.pos, as.yaw, as.look);
            if (Pedestrian* p = sim.pedestrians().find(a->ped))
                p->keep = true;
        }
        m_actors[as.name] = std::move(a);
    }
    if (!s.inCar.empty() && carId(s.inCar)) {
        putIn(sim, carId(s.inCar));
    } else {
        sim.dropPlayerAt(s.pos.x, s.pos.z, s.yaw, s.pos.y + 2.5f);
    }
    sim.changeHealth(100.0f - sim.health());
    m_failures = s.failures;
    m_objective = s.objective;
    m_timerOn = s.timerOn;
    m_timerLeft = s.timerLeft;
    m_timerLabel = s.timerLabel;
    m_objectiveAge = 0.0f;
    m_pc = s.pc;
    m_stepTime = 0.0f;
    m_phase = 0;
    m_talk.clear();
    m_lineActive = false;
    m_choice = ChoiceView();
    m_fade = 1.0f; // back in from black
    m_fadeTarget = 0.0f;
    m_letterboxTarget = 0.0f;
    m_cutsceneTitle.clear();
    endShots();
}

void MissionSystem::failNow(const std::string& why)
{
    m_failed = true;
    m_failReason = why;
    m_talk.clear();
    m_lineActive = false;
    m_choice = ChoiceView();
    m_letterboxTarget = 0.0f;
    m_fadeTarget = 0.0f;
    m_cutsceneTitle.clear();
    endShots();
    m_hint.clear();
    m_timerOn = false;
    setBanner("MISSION FAILED", why, false);
    redline::log::info("Mission failed: " + why);
}

void MissionSystem::passNow(Simulation& sim, StoryState& story)
{
    const Mission& m = m_missions[size_t(m_mission)];
    story.set("done." + m.id, 1);
    if (!m.variantOf.empty())
        story.set("done." + m.variantOf, 1); // later missions ask for the beat, whichever version it was
    if (m.repeatable)
        story.add("jobs." + m.id, 1); // how many times (the phone's job list shows it)
    std::string sub;
    const int reward = story.get("reward.pending"); // (rewards are paid on passing; see Op::Cash)
    story.erase("reward.pending");
    if (reward != 0 && giveCash)
        giveCash(reward);
    if (reward > 0)
        sub = "+$" + std::to_string(reward);
    setBanner("MISSION PASSED", sub.empty() ? m.title : sub, true);
    redline::log::info("Mission passed: " + m.title + (sub.empty() ? "" : " (" + sub + ")"));
    // Everything it spawned goes back to the world: the car Teo's in stays his.
    for (auto& [name, a] : m_actors)
        if (a->ped)
            if (Pedestrian* p = sim.pedestrians().find(a->ped)) {
                p->keep = false;
                if (a->state == Actor::State::Standing)
                    p->stationed = true;
            }
    m_actors.clear();
    for (auto& [name, id] : m_cars)
        if (Car* c = findCar(sim, id))
            c->keep = false;
    m_cars.clear();
    m_borrowed.clear();
    dropTails(sim); // a tail that wasn't dealt with drives off
    m_timerOn = false;
    const int ended = m_mission;
    m_mission = -1;
    m_passed = true;
    if (finished)
        finished(m_missions[size_t(ended)], true);
    m_failures.clear();
    m_objective.clear();
    m_hint.clear();
    m_letterboxTarget = 0.0f;
    m_fadeTarget = 0.0f;
    m_cutsceneTitle.clear();
    endShots();
    m_blips.clear();
    if (autosave)
        autosave();
}

bool MissionSystem::checkFailures(Simulation& sim)
{
    for (const Failure& f : m_failures) {
        bool hit = false;
        switch (f.kind) {
        case FailKind::Dead: hit = sim.wasted(); break;
        case FailKind::Busted: hit = sim.busted(); break;
        case FailKind::Wrecked: {
            const Car* c = findCar(sim, carId(f.a));
            hit = !c || c->damage >= 0.92f;
            break;
        }
        case FailKind::Far: {
            const Car* c = findCar(sim, carId(f.a));
            if (c && sim.playerCar() != c)
                hit = glm::length(c->current.position - sim.player().feet()) > f.x;
            break;
        }
        case FailKind::Late: hit = m_timerOn && m_timerLeft <= 0.0f; break;
        case FailKind::ActorDead: {
            const auto it = m_actors.find(f.a);
            if (it != m_actors.end() && it->second->ped) {
                const Pedestrian* p = sim.pedestrians().find(it->second->ped);
                hit = !p || p->wounds.dead;
            }
            break;
        }
        }
        if (hit)
            {
            failNow(f.text);
            return true;
        }
    }
    return false;
}

void MissionSystem::stepDialogue(const MissionInput& in, float dt)
{
    if (m_lineActive) {
        m_lineTime += dt;
        const bool talking = speaking && speaking();
        if ((m_lineTime >= m_line.duration && !talking) || m_lineTime >= m_line.duration * 2.0f + 3.0f ||
            (in.skipLine && m_lineTime > 0.3f))
            m_lineActive = false;
    }
    if (!m_lineActive && !m_talk.empty()) {
        m_line = m_talk.front();
        m_talk.pop_front();
        m_line.serial = ++m_lineSerial;
        m_lineActive = true;
        m_lineTime = 0.0f;
        m_said.push_back(m_line);
    }
}

void MissionSystem::stepActors(Simulation& sim, float dt)
{
    for (auto& [name, a] : m_actors) {
        Pedestrian* p = a->ped ? sim.pedestrians().find(a->ped) : nullptr;
        if (p) {
            a->lastPos = p->position;
            a->lastYaw = p->yaw;
        }
        switch (a->state) {
        case Actor::State::WalkingToCar: {
            Car* car = jobCar(sim, a->car);
            a->timer += dt;
            if (!car || !p) {
                a->state = Actor::State::InCar;
                break;
            }
            const CarModelData& model = sim.carModels()[size_t(car->model)];
            const glm::vec3 door = car->current.position + car->current.rotation * (model.driverDoor * glm::vec3(-1, 1, 1));
            if (p->state != Pedestrian::State::Responding && p->state != Pedestrian::State::Ragdoll &&
                p->state != Pedestrian::State::GettingUp && p->state != Pedestrian::State::Down && !p->wounds.dead) {
                p->state = Pedestrian::State::Responding;
                p->stateTime = 0.0f;
            }
            p->orders.goal = {door.x, door.z};
            p->orders.hasGoal = true;
            p->orders.speed = 3.2f;
            p->orders.arriveWithin = 0.5f;
            const float d = glm::length(glm::vec2(p->position.x - door.x, p->position.z - door.z));
            if (d < 1.3f || a->timer > 14.0f) {
                sim.pedestrians().remove(a->ped);
                a->ped = 0;
                a->state = Actor::State::InCar;
            }
            break;
        }
        case Actor::State::Escorted: {
            // Cuffed, a hand on the arm: half a step behind Teo's right shoulder.
            if (!p || p->wounds.dead)
                break;
            if (p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Down ||
                p->state == Pedestrian::State::GettingUp)
                break;
            p->state = Pedestrian::State::Responding;
            p->stateTime = 0.0f;
            p->fear = 0.0f;
            if (sim.playerCar()) { // Teo's driving off without them: they wait, hands behind their back
                p->orders.hasGoal = false;
                break;
            }
            const glm::vec3 me = sim.player().feet();
            const float yaw = sim.player().yaw();
            const glm::vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)};
            const glm::vec3 right{fwd.z, 0.0f, -fwd.x};
            const glm::vec3 spot = me - fwd * 0.7f + right * 0.55f;
            const float d = glm::length(glm::vec2(p->position.x - spot.x, p->position.z - spot.z));
            p->orders.goal = {spot.x, spot.z};
            p->orders.hasGoal = d > 0.35f;
            p->orders.speed = d > 3.0f ? 3.6f : d > 1.2f ? 2.2f : 1.3f;
            p->orders.arriveWithin = 0.3f;
            break;
        }
        case Actor::State::WalkingAway: {
            a->timer += dt;
            if (p && p->state != Pedestrian::State::Responding && p->state != Pedestrian::State::Ragdoll &&
                p->state != Pedestrian::State::Down && !p->wounds.dead)
                p->state = Pedestrian::State::Responding;
            if (!p || a->timer > 25.0f ||
                glm::length(glm::vec2(p->position.x - a->goal.x, p->position.z - a->goal.y)) < 1.2f) {
                if (a->ped)
                    sim.pedestrians().remove(a->ped);
                a->ped = 0;
                a->state = Actor::State::Gone;
            }
            break;
        }
        case Actor::State::Fleeing: {
            a->timer += dt;
            if (!p || p->wounds.dead)
                break; // (catch sees it)
            const glm::vec3 me = playerAt(sim);
            const float d = glm::length(glm::vec2(p->position.x - me.x, p->position.z - me.z));
            const bool knocked = p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Down ||
                                 p->state == Pedestrian::State::GettingUp;
            if (a->timer > 28.0f && !knocked) { // winded: they stop and give up
                p->stationed = true;
                p->post = p->position;
                p->postYaw = p->yaw;
                p->state = Pedestrian::State::HandsUp;
                p->stateTime = 0.0f;
                a->state = Actor::State::Standing;
                break;
            }
            if (!knocked && d < 60.0f) {
                if (p->state != Pedestrian::State::Fleeing)
                    sim.pedestrians().flee(m_world, *p, me);
                p->threat = me;
                p->fear = 1.0f;
                p->calmIn = 6.0f;
            }
            break;
        }
        default: break;
        }
    }
}

void MissionSystem::update(Simulation& sim, StoryState& story, const MissionInput& in, float dt)
{
    m_bannerAge += dt;
    m_objectiveAge += dt;
    m_cutsceneAge += dt;
    auto ease = [&](float& v, float target, float rate) {
        if (v < target)
            v = std::min(target, v + rate * dt);
        else
            v = std::max(target, v - rate * dt);
    };
    ease(m_fade, m_fadeTarget, 1.0f);
    ease(m_letterbox, m_letterboxTarget, 2.5f);

    if (const Car* c = sim.playerCar())
        m_lastCar = c->id;
    buildShot(sim, dt);
    if (m_mission < 0) {
        freeRoam(sim, story);
        return;
    }
    m_runTime += dt;
    if (m_failed) {
        m_blips.clear();
        if (in.retry && !sim.wasted() && !sim.busted() && m_checkpoint) {
            restore(sim, story, *m_checkpoint);
            m_failed = false;
            const Mission& m = m_missions[size_t(m_mission)];
            setBanner(m.title, "RETRY", true);
        } else if (in.giveUp && !sim.wasted() && !sim.busted()) {
            abandon(sim, story);
        }
        return;
    }
    if (m_timerOn)
        m_timerLeft = std::max(0.0f, m_timerLeft - dt);
    // A mission car waiting far from Teo can stand where the ground's collision
    // isn't loaded (it streams around him) and sink through: hold it up.
    for (const auto& [name, id] : m_cars) {
        Car* c = m_borrowed.count(name) ? nullptr : findCar(sim, id);
        if (!c || c == sim.playerCar())
            continue;
        const glm::vec3 p = c->current.position;
        const float ground = std::max(m_world.groundHeight({p.x, p.z}), 0.0f);
        if (p.y < ground - 1.5f)
            c->vehicle->teleport({p.x, ground + 0.8f, p.z}, c->current.rotation);
    }
    stepDialogue(in, dt);
    stepActors(sim, dt);
    stepTails(sim, story, in, dt);
    if (checkFailures(sim))
        return;
    run(sim, story, in, dt);
}

void MissionSystem::endShots()
{
    m_shotStep = -1;
    m_autoShots = false;
    m_inCutscene = false;
    m_autoA.clear();
}

sandbox::cam::Subject MissionSystem::subjectFor(const Simulation& sim, const std::string& name) const
{
    sandbox::cam::Subject out;
    if (name.empty())
        return out;
    auto fromCar = [&](const Car& c) {
        out.valid = true;
        out.car = true;
        out.feet = c.current.position - glm::vec3(0.0f, 0.5f, 0.0f);
        const glm::vec3 f = c.current.rotation * glm::vec3(0, 0, 1);
        out.yaw = std::atan2(f.x, f.z);
        out.eye = 1.15f;
        out.velocity = c.vehicle ? c.vehicle->state().velocity : glm::vec3(0.0f);
    };
    if (name == "teo") {
        if (const Car* c = sim.playerCar()) {
            fromCar(*c);
        } else {
            out.valid = true;
            out.feet = sim.player().feet();
            out.yaw = sim.player().yaw();
            out.velocity = sim.player().velocity();
        }
        return out;
    }
    if (const auto it = m_actors.find(name); it != m_actors.end()) {
        const Actor& a = *it->second;
        if (a.state == Actor::State::InCar)
            if (const Car* c = findCar(const_cast<Simulation&>(sim), carId(a.car))) {
                fromCar(*c);
                return out;
            }
        if (const Pedestrian* p = sim.pedestrians().find(a.ped)) {
            out.valid = true;
            out.feet = p->position;
            out.yaw = p->yaw;
        }
        return out;
    }
    if (const auto it = m_cars.find(name); it != m_cars.end()) {
        if (const Car* c = findCar(const_cast<Simulation&>(sim), it->second))
            fromCar(*c);
        return out;
    }
    if (const Mission* m = current())
        if (const Marker* k = m->marker(name)) {
            out.valid = true;
            out.feet = {k->at.x, std::max(m_world.groundHeight(k->at), 0.0f), k->at.y};
            out.yaw = k->hasKerb ? k->kerbYaw : 0.0f;
            out.eye = 1.6f;
        }
    return out;
}

void MissionSystem::buildShot(const Simulation& sim, float dt)
{
    using namespace sandbox::cam;
    m_haveShot = false;
    const Mission* m = current();
    if (!m || m_failed) {
        m_playPending = false;
        return;
    }
    m_shotAge += dt;
    ShotFrame& f = m_shotFrame;
    std::string a, b, look, focus, from;
    if (m_shotStep >= 0 && m_shotStep < int(m->steps.size()) && m->steps[size_t(m_shotStep)].op == Op::Shot) {
        const Step& s = m->steps[size_t(m_shotStep)];
        f.spec = s.shot;
        a = s.a, b = s.b, look = s.text, focus = s.d, from = s.c;
    } else if (m_autoShots && m_inCutscene) {
        // Coverage, as a crew would shoot it: an establishing wide, then the
        // speaker over the listener's shoulder (handheld, 50 or 65 mm), a
        // two-shot now and then, all on one side of the line.
        auto near = [&](const std::string& who) {
            const Subject me = subjectFor(sim, who);
            std::string best;
            float bestD = 9.0f;
            auto consider = [&](const std::string& other) {
                if (other == who)
                    return;
                const Subject o = subjectFor(sim, other);
                if (!o.valid || !me.valid)
                    return;
                const float d = glm::length(glm::vec2(o.feet.x - me.feet.x, o.feet.z - me.feet.z));
                if (d < bestD && d > 0.3f) {
                    bestD = d;
                    best = other;
                }
            };
            consider("teo");
            for (const auto& [name, actor] : m_actors)
                consider(name);
            return best;
        };
        const SpokenLine* l = line();
        if (m_autoA.empty()) {
            // Establishing: a slow rise on whoever's with Teo.
            m_autoSpec = ShotSpec{};
            m_autoSpec.kind = ShotKind::Wide;
            m_autoSpec.rig = Rig::Crane;
            m_autoSpec.mm = 24.0f;
            m_autoSpec.rise = 0.8f;
            m_autoSpec.length = 5.0f;
            m_autoA = "teo";
            m_autoB = near("teo");
            ++m_shotSerial;
            m_shotAge = 0.0f;
        } else if (l && l->serial != m_autoLine) {
            m_autoLine = l->serial;
            const std::string speaker = l->phone || !subjectFor(sim, l->cast).valid ? std::string("teo") : l->cast;
            const std::string listener = l->phone ? std::string() : near(speaker);
            const bool sameShot = speaker == m_autoA && m_autoSpec.kind == ShotKind::Single;
            ++m_autoCount;
            m_autoSpec = ShotSpec{};
            if (!listener.empty() && m_autoCount % 4 == 3) {
                m_autoSpec.kind = ShotKind::Two;
                m_autoSpec.mm = 32.0f;
                m_autoA = speaker;
                m_autoB = listener;
            } else {
                m_autoSpec.kind = ShotKind::Single;
                m_autoSpec.mm = (m_autoCount % 2) ? 50.0f : 65.0f;
                m_autoA = speaker;
                m_autoB = listener;
            }
            m_autoSpec.rig = Rig::Handheld;
            if (!sameShot || m_autoSpec.kind != ShotKind::Single) {
                ++m_shotSerial;
                m_shotAge = 0.0f;
            }
        }
        f.spec = m_autoSpec;
        a = m_autoA;
        b = m_autoSpec.kind == ShotKind::Wide ? std::string() : m_autoB;
        if (m_autoSpec.kind == ShotKind::Wide && !m_autoB.empty()) {
            // Look between Teo and whoever's with him.
            look.clear();
        }
    } else {
        if (m_playPending) {
            // `shot play`: one frame saying so, so the camera blends back.
            m_playPending = false;
            f = ShotFrame{};
            f.spec.kind = ShotKind::Play;
            f.spec.blend = m_playBlend;
            f.serial = m_shotSerial;
            f.scene = m_scene;
            f.cutscene = m_letterboxTarget > 0.5f;
            m_haveShot = true;
        }
        return;
    }
    m_playPending = false;
    f.serial = m_shotSerial;
    f.scene = m_scene;
    f.age = m_shotAge;
    f.cutscene = m_letterboxTarget > 0.5f;
    f.a = subjectFor(sim, a);
    f.b = subjectFor(sim, b);
    f.look = subjectFor(sim, look);
    f.focus = subjectFor(sim, focus);
    f.hasFrom = false;
    if (!from.empty())
        if (const Marker* k = m->marker(from)) {
            f.from = {k->at.x, std::max(m_world.groundHeight(k->at), 0.0f) + (f.spec.kind == ShotKind::Long ? 2.0f : 1.7f), k->at.y};
            f.hasFrom = true;
        }
    if (f.spec.kind == ShotKind::Wide && !f.look.valid && f.a.valid && f.b.valid && !f.hasFrom) {
        // An establishing wide on two people: aim between them.
        f.look = f.a;
        f.look.feet = (f.a.feet + f.b.feet) * 0.5f;
    }
    m_haveShot = f.a.valid || f.look.valid || f.hasFrom;
}

void MissionSystem::dropTails(Simulation& sim)
{
    for (auto& [name, t] : m_tails)
        if (t.agent)
            sim.traffic().removeAgent(t.agent);
    m_tails.clear();
}

void MissionSystem::stepTails(Simulation& sim, StoryState& story, const MissionInput& in, float dt)
{
    const Mission* m = current();
    if (!m)
        return;
    const glm::vec3 me = playerAt(sim);
    const Car* mine = sim.playerCar();
    const glm::vec3 myVel = mine ? glm::vec3(0.0f) : sim.player().velocity();
    for (auto& [name, t] : m_tails) {
        if (t.spotted)
            story.set("spotted." + m->id + "." + name, 1);
        if (t.rammed)
            story.set("rammed." + m->id + "." + name, 1);
        TrafficAgent* a = t.agent ? sim.traffic().findAgent(t.agent) : nullptr;
        if (!a)
            continue;
        const glm::vec2 d2(a->position.x - me.x, a->position.z - me.z);
        const float dist = glm::length(d2);
        if (t.rammed) {
            a->hold = true; // knocked out of it: sits where it stopped
            continue;
        }
        // Rammed: Teo's car hit it hard (close, and closing fast).
        if (mine && a->car && dist < 6.5f) {
            const glm::vec3 rel = mine->vehicle->state().velocity - a->car->vehicle->state().velocity;
            const glm::vec3 to = a->position - mine->current.position;
            const float closing = glm::length(to) > 0.01f ? glm::dot(rel, glm::normalize(to)) : 0.0f;
            if (closing > 5.0f || a->car->damage > 0.25f) {
                t.rammed = true;
                a->hold = true;
                story.set("rammed." + m->id + "." + name, 1);
                redline::log::info("Mission " + m->id + ": rammed the tail (" + name + ")");
                continue;
            }
        }
        // Spotted: Teo looks right at it, close enough to see who's in it, for a moment.
        if (!t.spotted && glm::length(in.look) > 0.5f && dist < 70.0f && dist > 1.0f) {
            const glm::vec3 to = glm::normalize(a->position + glm::vec3(0, 1.0f, 0) - (me + glm::vec3(0, 1.6f, 0)));
            const bool looking = glm::dot(glm::normalize(in.look), to) > std::cos(glm::radians(12.0f));
            t.seen = looking ? t.seen + dt : std::max(0.0f, t.seen - dt * 0.5f);
            if (t.seen > 1.2f) {
                t.spotted = true;
                story.set("spotted." + m->id + "." + name, 1);
                setBanner("", "That car's been behind you for blocks.", false);
                redline::log::info("Mission " + m->id + ": Teo spotted the tail (" + name + ")");
            }
        }
        if (t.spotted) {
            MissionBlip b;
            b.kind = MissionBlip::Kind::Car;
            b.at = {a->position.x, a->position.z};
            b.at3 = a->position + glm::vec3(0, 2.4f, 0);
            b.label = "Tail";
            m_blips.push_back(b);
        }
        // Follow, hanging back: a few car lengths at a light, further on the move.
        t.replan -= dt;
        const float mySpeed = mine ? carSpeed(*mine) : glm::length(myVel);
        if (dist < 22.0f && mySpeed < 2.0f) {
            a->hold = true;
        } else {
            a->hold = false;
            a->orders.speedCap = dist < 45.0f ? std::max(mySpeed * 0.95f, 4.0f) : 0.0f;
            if (t.replan <= 0.0f) {
                t.replan = 1.5f;
                sim.traffic().setDestination(m_world, *a, {me.x, me.z});
            }
        }
        // Left far behind (Teo drove off fast, or was put somewhere): it picks him up again further on.
        if (dist > 380.0f && !a->car) {
            const glm::vec2 back(me.x, me.z); // heading for Teo
            sim.traffic().removeAgent(t.agent);
            const glm::vec2 from = glm::vec2(me.x, me.z) + (d2 / dist) * 160.0f;
            static uint32_t serial2 = 0;
            TrafficAgent* n = sim.traffic().spawnService(m_world, t.model, t.paint, from, back, kTailUnit + 0x10000u + (++serial2 & 0xFFFFu));
            t.agent = n ? n->id : 0;
        }
    }
}

void MissionSystem::freeRoam(Simulation& sim, StoryState& story)
{
    m_blips.clear();
    if (m_failed)
        m_failed = false;
    // Saves from before beats set done.<beat>: a version done means the beat is.
    for (const Mission& v : m_missions)
        if (!v.variantOf.empty() && story.get("done." + v.id) && !story.get("done." + v.variantOf))
            story.set("done." + v.variantOf, 1);
    const glm::vec3 at = playerAt(sim);
    const float speed = sim.playerCar() ? carSpeed(*sim.playerCar()) : glm::length(sim.player().velocity());
    for (int i : available(story)) {
        const Mission& m = m_missions[size_t(i)];
        if (m.startMarker.empty())
            continue;
        const glm::vec2 p = markerPosition(m, m.startMarker);
        MissionBlip b;
        b.kind = MissionBlip::Kind::Start;
        b.at = p;
        b.at3 = {p.x, m_world.groundHeight(p), p.y};
        b.label = m.title;
        b.radius = m.startRadius;
        b.letter = char(std::toupper(static_cast<unsigned char>((m.giver.empty() ? m.title : m.giver)[0])));
        m_blips.push_back(b);
        const float d = glm::length(glm::vec2(at.x, at.z) - p);
        bool& armed = m_armed.try_emplace(i, true).first->second;
        if (d > m.startRadius + 6.0f)
            armed = true;
        if (armed && d < m.startRadius && speed < 4.0f && !sim.wasted() && !sim.busted() &&
            sim.services().wanted().stars() == 0) {
            armed = false;
            if (!m.board.empty()) { // a board to pick from (gigs/Bounty.h): the pick starts the run
                if (openBoard)
                    openBoard(m);
                return;
            }
            begin(sim, story, i);
            return;
        }
    }
}

void MissionSystem::run(Simulation& sim, StoryState& story, const MissionInput& in, float dt)
{
    m_blips.clear();
    m_hint.clear();
    for (int guard = 0; guard < 200 && m_mission >= 0 && !m_failed; ++guard) {
        const Mission& m = m_missions[size_t(m_mission)];
        if (m_pc >= int(m.steps.size())) {
            passNow(sim, story);
            return;
        }
        const int before = m_pc;
        const bool next = stepOnce(sim, story, in, dt);
        if (m_mission < 0 || m_failed)
            return;
        if (!next) {
            m_stepTime += dt;
            return;
        }
        if (m_pc == before)
            ++m_pc;
        m_stepTime = 0.0f;
        m_phase = 0;
        dt = 0.0f; // the next step starts fresh this frame
    }
}

bool MissionSystem::stepOnce(Simulation& sim, StoryState& story, const MissionInput& in, float dt)
{
    (void)dt;
    const Mission& m = m_missions[size_t(m_mission)];
    const Step& s = m.steps[size_t(m_pc)];
    const glm::vec3 me = playerAt(sim);
    auto markerBlip = [&](const std::string& marker, float radius, const std::string& label) {
        const glm::vec2 p = markerPosition(m, marker);
        MissionBlip b;
        b.kind = MissionBlip::Kind::Destination;
        b.at = p;
        b.at3 = {p.x, m_world.groundHeight(p), p.y};
        b.radius = radius;
        b.route = true;
        b.label = label;
        m_blips.push_back(b);
    };
    switch (s.op) {
    case Op::Nop: return true;
    case Op::Objective:
        m_objective = fill(s.text);
        m_objectiveAge = 0.0f;
        return true;
    case Op::Say: say(s.a, s.text, s.flag); return true;
    case Op::WaitTalk: return m_talk.empty() && !m_lineActive;
    case Op::Wait: return m_stepTime >= s.x;
    case Op::Cutscene:
        m_letterboxTarget = 1.0f;
        m_cutsceneTitle = s.text;
        m_cutsceneAge = 0.0f;
        endShots();
        m_inCutscene = true;
        m_autoShots = true; // until a `shot` step says otherwise
        ++m_scene;
        m_autoLine = m_lineSerial;
        m_autoCount = 0;
        m_autoA.clear();
        return true;
    case Op::Shot:
        // Shots cut as lines start: wait for what's been said to finish.
        if (!m_talk.empty() || m_lineActive)
            return false;
        m_autoShots = false;
        if (s.shot.kind == sandbox::cam::ShotKind::Play) {
            m_shotStep = -1;
            m_playPending = true;
            m_playBlend = s.shot.blend;
        } else {
            if (!m_inCutscene && m_shotStep < 0)
                ++m_scene; // a shot outside a cutscene starts its own scene
            m_shotStep = m_pc;
            ++m_shotSerial;
            m_shotAge = 0.0f;
        }
        return true;
    case Op::CutsceneEnd:
        m_letterboxTarget = 0.0f;
        m_cutsceneTitle.clear();
        endShots();
        return true;
    case Op::FadeOut:
        m_fadeTarget = 1.0f;
        return m_fade >= 0.999f;
    case Op::FadeIn: m_fadeTarget = 0.0f; return true;
    case Op::Time:
        if (setTimeOfDay)
            setTimeOfDay(std::clamp(s.n, 0, 3));
        return true;
    case Op::Teleport: {
        const glm::vec2 p = markerPosition(m, s.a);
        sim.dropPlayerAt(p.x, p.y, yawFromHeading(s.x));
        return true;
    }
    case Op::Car: {
        if (Car* old = findCar(sim, carId(s.a)))
            if (sim.playerCar() != old)
                sim.cars().remove(old);
        const glm::vec2 p = markerPosition(m, s.b);
        const float yaw = s.x > 1e8f ? markerYaw(m, s.b) : yawFromHeading(s.x);
        int model = s.n == -2   ? std::max(carModelWithLivery(Livery::TowTruck), 0)
                    : s.n == -4 ? std::max(carModelWithLivery(Livery::SnowPlow), 0)
                    : s.n == -5 ? std::max(carModelWithLivery(Livery::IceCream), 0)
                    : !s.c.empty() ? story.get(s.c)
                                   : s.n;
        if (s.n == -3) { // the quickest everyday car: most torque for its weight
            float best = -1.0f;
            for (int i = 0; i < int(sim.carModels().size()) && i < int(carCatalogue().size()); ++i) {
                if (carCatalogue()[size_t(i)].livery != Livery::None)
                    continue;
                const auto& ph = sim.carModels()[size_t(i)].physics;
                const float r = ph.engineTorque / std::max(ph.mass, 1.0f);
                if (r > best) {
                    best = r;
                    model = i;
                }
            }
            model = std::max(model, 0);
        }
        const int paint = !s.d.empty() ? story.get(s.d) : s.m;
        const uint32_t id = spawnCar(sim, model, uint32_t(std::max(paint, 0)), p, yaw);
        if (id)
            m_cars[s.a] = id;
        else
            redline::log::warn("Mission: couldn't spawn the car \"" + s.a + "\"");
        return true;
    }
    case Op::PutIn: putIn(sim, carId(s.a)); return true;
    case Op::Enter: {
        if (s.a == "any")
            return sim.playerCar() != nullptr;
        Car* car = findCar(sim, carId(s.a));
        if (!car) {
            failNow("The car is gone.");
            return false;
        }
        if (sim.playerCar() == car)
            return true;
        MissionBlip b;
        b.kind = MissionBlip::Kind::Car;
        b.at = {car->current.position.x, car->current.position.z};
        b.at3 = car->current.position + glm::vec3(0, 1.6f, 0);
        b.route = true;
        b.label = "Car";
        m_blips.push_back(b);
        return false;
    }
    case Op::Reach: {
        const glm::vec2 p = markerPosition(m, s.a);
        markerBlip(s.a, s.x, "");
        const float d = glm::length(glm::vec2(me.x, me.z) - p);
        const Car* car = sim.playerCar();
        bool mode = true;
        if (s.b == "on_foot") mode = !car;
        else if (s.b == "in_car") mode = car != nullptr;
        else if (s.b == "in") mode = car && car->id == carId(s.c);
        if (d < s.x && !mode) {
            m_hint = s.b == "on_foot" ? "Get out of the car" : s.b == "in" ? "You need the mission car" : "You need a car";
            return false;
        }
        if (d < s.x && s.flag && car && carSpeed(*car) > 1.5f) {
            m_hint = "Stop here";
            return false;
        }
        return d < s.x && mode;
    }
    case Op::Actor: {
        if (auto old = m_actors.find(s.a); old != m_actors.end() && old->second->ped)
            sim.pedestrians().remove(old->second->ped);
        const glm::vec2 p = markerPosition(m, s.b);
        auto a = std::make_unique<Actor>();
        a->cast = s.a;
        if (s.n >= 0) {
            a->look = s.n;
        } else if (auto pinned = m_castLooks.find(s.a); pinned != m_castLooks.end()) {
            a->look = pinned->second; // the face in the file
        } else { // random: an everyday look that fits the voice (a woman's voice, a woman)
            int voice = -1;
            if (auto v = m_castVoices.find(s.a); v != m_castVoices.end())
                voice = v->second;
            else
                for (const CastMember& c : m.cast)
                    if (c.id == s.a && c.voice >= 0)
                        voice = c.voice;
            std::vector<int> fits;
            const int civilians = std::min<int>(kCivilianLooks, int(pedLooks().size()));
            for (int i = 0; i < civilians; ++i)
                if (voice < 0 || pedLooks()[size_t(i)].female == womanVoice(voice))
                    fits.push_back(i);
            a->look = fits.empty() ? int(m_rng() % uint32_t(std::max(civilians, 1)))
                                   : fits[m_rng() % fits.size()];
        }
        a->state = Actor::State::Standing;
        const float y = sim.pedestrians().groundHeight(m_world, p);
        a->ped = sim.pedestrians().spawnStaff({p.x, y, p.y}, yawFromHeading(s.x), a->look);
        if (Pedestrian* ped = sim.pedestrians().find(a->ped))
            ped->keep = true;
        a->lastPos = {p.x, y, p.y};
        m_actors[s.a] = std::move(a);
        return true;
    }
    case Op::Board: {
        auto& slot = m_actors[s.a];
        if (!slot)
            slot = std::make_unique<Actor>();
        if (slot->ped)
            sim.pedestrians().remove(slot->ped);
        slot->ped = 0;
        slot->cast = s.a;
        slot->state = Actor::State::InCar;
        for (const auto& [name, id] : m_cars)
            if (sim.playerCar() && id == sim.playerCar()->id)
                slot->car = name;
        return true;
    }
    case Op::Pickup: {
        auto it = m_actors.find(s.a);
        if (it == m_actors.end())
            return true;
        Actor& a = *it->second;
        if (a.state == Actor::State::InCar)
            return true;
        Car* car = jobCar(sim, s.b);
        if (!car) {
            if (s.b == "any") {
                m_hint = "Get a car";
                return false;
            }
            failNow("The car is gone.");
            return false;
        }
        const std::string name = castName(s.a);
        Pedestrian* p = a.ped ? sim.pedestrians().find(a.ped) : nullptr;
        const glm::vec3 at = p ? p->position : a.lastPos;
        MissionBlip b;
        b.kind = MissionBlip::Kind::Person;
        b.at = {at.x, at.z};
        b.at3 = at + glm::vec3(0, 2.2f, 0);
        if (a.state == Actor::State::Escorted) // at Teo's shoulder: the car comes to them
            a.state = Actor::State::Standing;
        b.route = a.state == Actor::State::Standing;
        b.radius = a.state == Actor::State::Standing ? 9.0f : 0.0f;
        b.label = name;
        m_blips.push_back(b);
        const float d = glm::length(glm::vec2(car->current.position.x - at.x, car->current.position.z - at.z));
        if (a.state == Actor::State::Standing) {
            if (sim.playerCar() != car) {
                if (d < 14.0f)
                    m_hint = "Get back in the car";
                return false;
            }
            if (d < 12.0f && carSpeed(*car) < 1.5f && p) {
                p->stationed = false;
                p->keep = true;
                p->state = Pedestrian::State::Responding;
                p->stateTime = 0.0f;
                a.state = Actor::State::WalkingToCar;
                a.car = s.b;
                a.timer = 0.0f;
                if (s.b == "any") { // Teo's own car: the mission borrows it, never takes it away
                    m_cars["any"] = car->id;
                    m_borrowed.insert("any");
                }
            } else if (d < 12.0f) {
                m_hint = "Stop to pick up " + name;
            }
            return false;
        }
        if (a.state == Actor::State::WalkingToCar) {
            if (d > 30.0f) { // drove off: they wait where they are
                if (p) {
                    p->state = Pedestrian::State::Idle;
                    p->orders.hasGoal = false;
                }
                a.state = Actor::State::Standing;
            } else {
                m_hint = name + " is getting in";
            }
            return false;
        }
        return a.state == Actor::State::Gone; // (gone: nothing to wait for)
    }
    case Op::Drop: {
        auto it = m_actors.find(s.a);
        if (it == m_actors.end() || it->second->state != Actor::State::InCar)
            return true;
        Actor& a = *it->second;
        Car* car = jobCar(sim, s.b);
        if (!car)
            return true;
        if (carSpeed(*car) > 1.5f) {
            m_hint = "Stop to let " + castName(s.a) + " out";
            return false;
        }
        const CarModelData& model = sim.carModels()[size_t(car->model)];
        const glm::vec3 door = car->current.position + car->current.rotation * (model.driverDoor * glm::vec3(-1, 1, 1));
        const glm::vec2 goal = markerPosition(m, s.c);
        const float y = sim.pedestrians().groundHeight(m_world, {door.x, door.z});
        a.ped = sim.pedestrians().spawnStaff({door.x, y, door.z}, std::atan2(goal.x - door.x, goal.y - door.z), a.look);
        if (Pedestrian* p = sim.pedestrians().find(a.ped)) {
            p->stationed = false;
            p->keep = true;
            p->state = Pedestrian::State::Responding;
            p->orders.goal = goal;
            p->orders.hasGoal = true;
            p->orders.speed = 1.6f;
            p->orders.arriveWithin = 0.8f;
        }
        a.goal = goal;
        a.timer = 0.0f;
        a.state = Actor::State::WalkingAway;
        return true;
    }
    case Op::Timer:
        if (s.a == "stop") {
            // What was left, for the steps after (`if timer.left > 0`: they made it).
            if (m_timerOn)
                story.set("timer.left", std::max(0, int(std::floor(m_timerLeft))));
            m_timerOn = false;
        } else {
            m_timerOn = true;
            m_timerLeft = s.x;
            if (s.a == "route") { // city blocks there, at a fair 11 m/s, plus a moment to get going
                const glm::vec2 to = markerPosition(m, s.b);
                const float blocks = std::abs(to.x - me.x) + std::abs(to.y - me.z);
                m_timerLeft = std::round(15.0f + blocks / 11.0f * std::max(s.x, 0.1f));
            }
            m_timerTotal = std::max(m_timerLeft, 1.0f);
            m_timerLabel = fill(s.text);
        }
        return true;
    case Op::CashLeft:
        if (m_timerOn)
            story.add("reward.pending", int(std::floor(m_timerLeft)) * int(std::lround(s.x)));
        return true;
    case Op::Roll:
        story.set("roll." + m.id + "." + s.a, 1 + int(m_rng() % uint32_t(std::max(s.n, 1))));
        return true;
    case Op::Flee:
    case Op::Fight: {
        auto it = m_actors.find(s.a);
        Pedestrian* p = it == m_actors.end() || !it->second->ped ? nullptr : sim.pedestrians().find(it->second->ped);
        if (!p)
            return true;
        p->stationed = false;
        p->keep = true;
        it->second->timer = 0.0f;
        if (s.op == Op::Flee) {
            sim.pedestrians().flee(m_world, *p, playerAt(sim));
            it->second->state = Actor::State::Fleeing;
        } else {
            sim.fight().engage(*p, 0, true, false);
            it->second->state = Actor::State::Fighting;
        }
        return true;
    }
    case Op::Catch: {
        auto it = m_actors.find(s.a);
        if (it == m_actors.end() || !it->second->ped) {
            story.set("caught." + m.id + "." + s.a, 2); // nobody there to catch: as good as gone
            return true;
        }
        Actor& a = *it->second;
        Pedestrian* p = sim.pedestrians().find(a.ped);
        const std::string name = castName(s.a);
        if (!p || p->wounds.dead) {
            story.set("caught." + m.id + "." + s.a, 2);
            a.state = Actor::State::Gone; // the body stays where it fell
            if (p)
                p->keep = false;
            a.ped = 0;
            redline::log::info("Caught " + name + ": dead");
            return true;
        }
        MissionBlip b;
        b.kind = MissionBlip::Kind::Person;
        b.at = {p->position.x, p->position.z};
        b.at3 = p->position + glm::vec3(0, 2.2f, 0);
        b.route = true;
        b.label = name;
        m_blips.push_back(b);
        const glm::vec3 me = sim.player().feet();
        const float d = glm::length(glm::vec2(p->position.x - me.x, p->position.z - me.z));
        const bool down = p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Ragdoll ||
                          (a.state == Actor::State::Fighting && p->state == Pedestrian::State::GettingUp);
        if ((!sim.playerCar() && d < 1.9f) || (down && d < 4.0f)) {
            story.set("caught." + m.id + "." + s.a, 1);
            if (a.state == Actor::State::Fighting) {
                p->inFight = false; // the fight lets go of them next step
                p->held = false;
            }
            p->stationed = true;
            p->post = p->position;
            p->postYaw = p->yaw;
            if (!down) {
                p->state = Pedestrian::State::HandsUp;
                p->stateTime = 0.0f;
            }
            a.state = Actor::State::Standing;
            redline::log::info("Caught " + name + ": alive");
            return true;
        }
        if (down)
            m_hint = name + " is down: get over there";
        else if (sim.playerCar() && d < 25.0f)
            m_hint = "Get out and grab " + name;
        return false;
    }
    case Op::Burn: {
        const glm::vec2 at = markerPosition(m, s.a);
        const glm::vec3 p{at.x, std::max(m_world.groundHeight(at), 0.0f) + 1.0f, at.y};
        const int b = sim.destruction().igniteNear(p, s.x, true);
        char line[160];
        std::snprintf(line, sizeof line, "Mission %s: burn %s -> building %d", m.id.c_str(), s.a.c_str(), b);
        redline::log::info(line);
        return true;
    }
    case Op::Shoot: {
        story.set("alive." + s.a, 0);
        auto it = m_actors.find(s.a);
        Pedestrian* p = it == m_actors.end() || !it->second->ped ? nullptr : sim.pedestrians().find(it->second->ped);
        if (!p)
            return true; // off screen: they're just gone
        if (p->wounds.dead)
            return true;
        p->inFight = false;
        p->held = false;
        const int chest = redline::physics::Chest;
        const glm::vec3 point = p->bones[size_t(chest)].position;
        glm::vec3 push = glm::vec3(std::sin(p->yaw), 0.0f, std::cos(p->yaw)) * -60.0f;
        if (!s.b.empty()) { // a real shot from the shooter: flash, tracer and the gun's sound
            auto sh = m_actors.find(s.b);
            if (Pedestrian* g = sh == m_actors.end() || !sh->second->ped ? nullptr : sim.pedestrians().find(sh->second->ped)) {
                glm::vec3 d = point - g->position;
                d.y = 0.0f;
                if (glm::length(d) > 0.01f) {
                    d = glm::normalize(d);
                    g->yaw = std::atan2(d.x, d.z);
                    push = d * 60.0f;
                }
                combat::ShotEvent shot;
                shot.weapon = combat::WeaponId::Pistol;
                shot.muzzle = g->position + glm::vec3(0.0f, 1.4f, 0.0f) + d * 0.55f;
                shot.end = point;
                shot.hit = true;
                sim.combat().pushShot(shot);
            }
        }
        sim.pedestrians().wound(*p, chest, damage::Cause::Bullet, 6.0f, push, point, damage::Organ::Heart);
        it->second->state = Actor::State::Gone; // the body stays where it fell
        p->keep = false;
        it->second->ped = 0;
        redline::log::info("Mission " + m.id + ": " + castName(s.a) + " was shot");
        return true;
    }
    case Op::Blast: {
        const glm::vec2 at = markerPosition(m, s.a);
        const glm::vec3 c{at.x, std::max(m_world.groundHeight(at), 0.0f) + 1.0f, at.y};
        sim.blastAt(c, s.x, 1.0f);
        sim.destruction().blast(c, s.x, 1.0f);
        sim.fuel().blast(c, s.x, 1.0f);
        redline::log::info("Mission " + m.id + ": blast at " + s.a);
        return true;
    }
    case Op::Collapse: {
        const glm::vec2 at = markerPosition(m, s.a);
        const int b = sim.destruction().demolishNear({at.x, std::max(m_world.groundHeight(at), 0.0f) + 1.0f, at.y}, s.x, 1.0f);
        char line[160];
        std::snprintf(line, sizeof line, "Mission %s: collapse %s -> building %d", m.id.c_str(), s.a.c_str(), b);
        redline::log::info(line);
        return true;
    }
    case Op::PumpFire: {
        const glm::vec2 at = markerPosition(m, s.a);
        const int st = sim.fuel().pumpFireNear({at.x, std::max(m_world.groundHeight(at), 0.0f), at.y}, s.x);
        char line[160];
        std::snprintf(line, sizeof line, "Mission %s: pump fire at %s -> station %d", m.id.c_str(), s.a.c_str(), st);
        redline::log::info(line);
        return true;
    }
    case Op::CarFire: {
        const glm::vec2 at = markerPosition(m, s.a);
        const bool lit = sim.igniteNearestCar({at.x, std::max(m_world.groundHeight(at), 0.0f) + 0.5f, at.y}, s.x);
        redline::log::info("Mission " + m.id + ": car fire at " + s.a + (lit ? "" : " (no car there)"));
        return true;
    }
    case Op::Tail: {
        dropTails(sim); // (one per name; a retry starts it again)
        const glm::vec2 at = markerPosition(m, s.b);
        const glm::vec3 me = playerAt(sim);
        static uint32_t serial = 0;
        TrafficAgent* a = sim.traffic().spawnService(m_world, s.n, uint32_t(s.m), at, {me.x, me.z}, kTailUnit + (++serial & 0xFFFFu));
        Tail t;
        t.model = s.n;
        t.paint = uint32_t(s.m);
        t.agent = a ? a->id : 0;
        m_tails[s.a] = t;
        story.set("spotted." + m.id + "." + s.a, 0);
        story.set("rammed." + m.id + "." + s.a, 0);
        redline::log::info("Mission " + m.id + ": a car (" + s.a + ") is tailing Teo");
        return true;
    }
    case Op::Ram: {
        auto it = m_tails.find(s.a);
        if (it == m_tails.end() || it->second.rammed)
            return true;
        m_hint = "Ram the car that's following you";
        return false;
    }
    case Op::Scrap: {
        Car* c = jobCar(sim, s.a);
        if (c) {
            if (sim.playerCar() == c) { // Teo steps out on the driver's side
                const glm::vec3 side = c->current.rotation * glm::vec3(1.9f, 0.0f, 0.0f);
                const glm::vec3 fwd = c->current.rotation * glm::vec3(0, 0, 1);
                sim.dropPlayerAt(c->current.position.x + side.x, c->current.position.z + side.z, std::atan2(fwd.x, fwd.z));
            }
            sim.cars().remove(c);
        }
        m_cars.erase(s.a);
        m_borrowed.erase(s.a);
        return true;
    }
    case Op::Vanish: {
        auto it = m_actors.find(s.a);
        if (it != m_actors.end()) {
            if (it->second->ped)
                sim.pedestrians().remove(it->second->ped);
            it->second->ped = 0;
            it->second->state = Actor::State::Gone;
            it->second->car.clear();
        }
        return true;
    }
    case Op::Winch: {
        Car* target = findCar(sim, carId(s.a));
        if (!target) // gone (driven off, burned): nothing left to hook
            return true;
        Car* truck = jobCar(sim, s.b);
        MissionBlip b;
        b.kind = MissionBlip::Kind::Car;
        b.at = {target->current.position.x, target->current.position.z};
        b.at3 = target->current.position + glm::vec3(0.0f, 2.2f, 0.0f);
        b.route = true;
        b.label = "Hook it";
        m_blips.push_back(b);
        if (!truck || sim.playerCar() != truck) {
            m_winch = 0.0f;
            m_hint = "Get in the tow truck";
            return false;
        }
        const CarModelData& model = sim.carModels()[size_t(truck->model)];
        // The deck's tail, behind the rear wheels: where the winch line comes off.
        const glm::vec3 tail = truck->current.position + truck->current.rotation * glm::vec3(0.0f, 0.0f, -model.halfExtents.z);
        const float d = glm::length(glm::vec2(tail.x - target->current.position.x, tail.z - target->current.position.z));
        if (d > 6.5f) {
            m_winch = 0.0f;
            if (d < 30.0f)
                m_hint = "Back the deck up to the car";
            return false;
        }
        if (carSpeed(*truck) > 1.0f) {
            m_winch = 0.0f;
            m_hint = "Stop to hook it up";
            return false;
        }
        m_winch += dt;
        char buf[64];
        std::snprintf(buf, sizeof buf, "Winching it onto the deck... %d%%", int(std::min(m_winch / 6.0f, 1.0f) * 100.0f));
        m_hint = buf;
        if (m_winch < 6.0f) // real rollbacks take a minute or two; six seconds of it here
            return false;
        truck->deckModel = target->model;
        truck->deckPaint = target->paintPick;
        story.set("winched." + m.id + "." + s.a, 1);
        sim.cars().remove(target);
        m_cars.erase(s.a);
        m_winch = 0.0f;
        return true;
    }
    case Op::Sell: {
        Car* truck = jobCar(sim, s.a);
        const int sold = sim.city().playerIceCreamSold(), cash = sim.city().playerIceCreamTakings();
        if (m_plowBase < 0) {
            m_plowBase = sold;
            m_takingsBase = cash;
        }
        story.set("ice.sold", sold - m_plowBase);
        story.set("ice.cash", cash - m_takingsBase);
        const int left = int(s.x) - (sold - m_plowBase);
        if (left <= 0) {
            m_plowBase = -1;
            return true;
        }
        if (!truck || sim.playerCar() != truck) {
            m_hint = "Get in the truck";
            return false;
        }
        const city::Crew* mine = sim.city().playerIceCream();
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s - %d sold, $%d. %d to go",
                      mine && mine->selling ? (mine->queue.empty() ? "Window's open" : "Serving")
                      : mine && mine->tune  ? "Tune's playing: find a busy block and pull up at the kerb"
                                            : "Slow down so they hear you",
                      sold - m_plowBase, cash - m_takingsBase, left);
        m_hint = buf;
        return false;
    }
    case Op::Plow: {
        Car* truck = jobCar(sim, s.a);
        const int done = sim.city().playerFacesPlowed();
        if (m_plowBase < 0)
            m_plowBase = done;
        const int left = int(s.x) - (done - m_plowBase);
        story.set("plow.faces", done - m_plowBase);
        if (left <= 0) {
            m_plowBase = -1;
            return true;
        }
        if (!truck || sim.playerCar() != truck) {
            m_hint = "Get in the plow";
            return false;
        }
        char buf[96];
        std::snprintf(buf, sizeof buf, "%s - %d more %s to plow", sim.city().playerBladeDown() ? "Blade down" : "Find a snowy street",
                      left, left == 1 ? "block" : "blocks");
        m_hint = buf;
        return false;
    }
    case Op::Hit: {
        const std::string key = "hit." + m.id + "." + s.a;
        auto it = m_actors.find(s.a);
        Pedestrian* p = it == m_actors.end() || !it->second->ped ? nullptr : sim.pedestrians().find(it->second->ped);
        if (p && p->wounds.dead) {
            const damage::Cause c = p->wounds.causeOfDeath;
            const bool accident = c == damage::Cause::Vehicle || c == damage::Cause::Fall;
            story.set(key, accident ? 3 : 1);
            p->keep = false;
            it->second->ped = 0;
            it->second->state = Actor::State::Gone;
            return true;
        }
        if (!p) { // never turned up, or already gone
            story.set(key, 2);
            return true;
        }
        Actor& a = *it->second;
        const glm::vec3 me = playerAt(sim);
        const float d = glm::length(glm::vec2(p->position.x - me.x, p->position.z - me.z));
        // Spooked: a gun out and aimed close by, or they're already running.
        const bool gunUp = !sim.playerCar() && sim.combat().current() != combat::WeaponId::Fists && sim.combat().aiming();
        if (a.state != Actor::State::Fleeing && gunUp && d < 28.0f) {
            p->stationed = false;
            sim.pedestrians().flee(m_world, *p, me);
            a.state = Actor::State::Fleeing;
            a.timer = 0.0f;
        }
        const bool gone = (a.state == Actor::State::Fleeing && d > 140.0f) || m_stepTime > s.x;
        if (gone) {
            sim.pedestrians().remove(a.ped);
            a.ped = 0;
            a.state = Actor::State::Gone;
            story.set(key, 2);
            return true;
        }
        return false;
    }
    case Op::Damage: {
        const Car* car = jobCar(sim, s.a);
        story.set(s.b, car ? int(std::lround(std::clamp(car->damage, 0.0f, 1.0f) * 100.0f)) : 100);
        return true;
    }
    case Op::Unload: {
        Car* truck = jobCar(sim, s.a);
        if (!truck || truck->deckModel < 0)
            return true;
        const glm::vec2 p = markerPosition(m, s.b);
        const float yaw = s.x > 1e8f ? markerYaw(m, s.b) : yawFromHeading(s.x);
        const uint32_t id = spawnCar(sim, truck->deckModel, truck->deckPaint, p, yaw);
        truck->deckModel = -1;
        if (Car* c = findCar(sim, id))
            c->keep = false; // parked in the lot now: the yard's car
        return true;
    }
    case Op::Escort: {
        auto it = m_actors.find(s.a);
        if (it != m_actors.end() && it->second->ped && it->second->state == Actor::State::Standing) {
            it->second->state = Actor::State::Escorted;
            if (Pedestrian* p = sim.pedestrians().find(it->second->ped)) {
                p->stationed = false;
                p->keep = true;
            }
        }
        return true;
    }
    case Op::Wanted: sim.setWanted(s.n); return true;
    case Op::LoseCops: {
        const int stars = sim.services().wanted().stars();
        if (stars > 0) {
            m_hint = "Lose the cops";
            return false;
        }
        return true;
    }
    case Op::Choice: {
        if (m_phase == 0) {
            m_phase = 1;
            m_choice.open = true;
            m_choice.prompt = s.text;
            m_choice.options.clear();
            for (const auto& o : s.options)
                m_choice.options.push_back(o.second);
            m_choice.timeTotal = std::max(s.x, 1.0f);
            m_choice.timeLeft = m_choice.timeTotal;
            m_choice.defaultOption = std::clamp(s.n, 0, int(s.options.size()));
        }
        m_choice.timeLeft = std::max(0.0f, m_choice.timeTotal - m_stepTime);
        int pick = 0;
        if (in.choose >= 1 && in.choose <= int(s.options.size()))
            pick = in.choose;
        else if (m_choice.timeLeft <= 0.0f)
            pick = m_choice.defaultOption > 0 ? m_choice.defaultOption : 1;
        if (!pick)
            return false;
        story.set("choice." + m.id + "." + s.a, pick);
        m_choice = ChoiceView();
        redline::log::info("Choice " + s.a + ": " + s.options[size_t(pick - 1)].first);
        return true;
    }
    case Op::Set: story.set(s.a, s.n); return true;
    case Op::Add: story.add(s.a, s.n); return true;
    case Op::Cash: story.add("reward.pending", s.a.empty() ? s.n : story.get(s.a)); return true; // paid when the mission's passed
    case Op::Log: story.log(fill(s.text)); return true;
    case Op::Checkpoint:
        takeSnapshot(sim, story, m_pc + 1);
        return true;
    case Op::FailIf: {
        m_failures.erase(std::remove_if(m_failures.begin(), m_failures.end(),
                                        [&](const Failure& f) { return f.kind == s.fail && f.a == s.a; }),
                         m_failures.end());
        m_failures.push_back({s.fail, s.a, s.text.empty() ? "Mission failed." : fill(s.text), s.x});
        return true;
    }
    case Op::ClearFail:
        m_failures.erase(std::remove_if(m_failures.begin(), m_failures.end(),
                                        [&](const Failure& f) { return f.kind == s.fail && (s.a.empty() || f.a == s.a); }),
                         m_failures.end());
        return true;
    case Op::Jump:
        m_pc = s.target;
        return true;
    case Op::JumpIfNot:
        if (!story.test(s.text))
            m_pc = s.target;
        return true;
    case Op::Pass: passNow(sim, story); return false;
    case Op::Fail: failNow(s.text.empty() ? "Mission failed." : fill(s.text)); return false;
    }
    return true;
}

} // namespace sandbox::story
