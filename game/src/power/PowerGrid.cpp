#include "power/PowerGrid.h"

#include "CarModels.h"
#include "Pedestrians.h"
#include "Random.h"
#include "ShyTown.h"
#include "Traffic.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::power {

namespace {

// ComEdy's line truck (the Halt-Tek bucket truck the city's line crews drive), else the F-1500 pickup.
int truckModel()
{
    const int m = carModelWithLivery(Livery::Utility);
    return m >= 0 ? m : 4;
}
constexpr uint32_t kCrewUnitBase = 0x40000000u;
constexpr float kCrewRange = 450.0f;     // crews are only acted out this close to the player
constexpr float kGateCutSeconds = 2.5f, kTripSeconds = 3.5f;

float flicker(float t)
{
    return (std::sin(t * 37.0f) + std::sin(t * 23.7f + 1.3f) + std::sin(t * 61.0f)) > 0.6f ? 1.0f : 0.15f;
}

} // namespace

int Substation::blownTransformers() const
{
    int n = 0;
    for (float hp : transformer)
        n += hp <= 0.0f;
    return n;
}

PowerGrid::PowerGrid(const World& world) : m_world(world)
{
    const auto& defs = substationDefs();
    const auto& sites = world.utilitySites();
    for (size_t i = 0; i < defs.size() && i < sites.size(); ++i) {
        Substation s;
        s.index = int(i);
        s.def = &defs[i];
        s.site = &sites[i];
        const glm::vec2 a = shytown::toWorld(defs[i].areaMin, world.origin());
        const glm::vec2 b = shytown::toWorld(defs[i].areaMax, world.origin());
        s.areaMin = glm::min(a, b);
        s.areaMax = glm::max(a, b);
        m_stations.push_back(s);
    }
}

PowerGrid::~PowerGrid() = default;

const std::array<int, 11>& PowerGrid::sequenceOrder()
{
    // Stockyards, the West Side, Logan Fields, Kowal Park, the far North, The
    // Ring, Midway Park, Steel Harbor, then Lark, Ironwood and Saltmarsh
    // counties: round the city, then out to the plant.
    static const std::array<int, 11> order{5, 3, 2, 0, 1, 4, 6, 7, 8, 9, 10};
    return order;
}

const char* PowerGrid::sequenceClue(int step)
{
    static const char* const clues[11] = {
        "Where the cattle slept, the lights die first.",
        "Then the glasshouse goes black.",
        "The boulevards next, where the lowriders cruise.",
        "Then the banquet halls of Little Warsaw.",
        "The beaches up north lose their glow.",
        "The Ring goes quiet under the El.",
        "The gothic quads, in the dark.",
        "The dead mill dies twice.",
        "The farms of the north.",
        "The mountains.",
        "And last, the marsh by the towers. Unit 0 wakes.",
    };
    return step >= 0 && step < 11 ? clues[step] : "";
}

float PowerGrid::level(const Substation& s, float time) const
{
    if (s.dark()) {
        const float since = time - s.downAt;
        return since < 1.1f ? (since < 0.05f ? 0.0f : flicker(time) * (0.4f + 0.6f * since)) : 1.0f;
    }
    const float since = time - s.restoredAt;
    if (since >= 0.0f && since < 1.4f) // coming back on: a stutter, then steady
        return flicker(time + 3.0f) < 0.5f ? 1.0f - since / 1.4f : 0.0f;
    return 0.0f;
}

float PowerGrid::power(glm::vec2 p) const
{
    float dark = 0.0f;
    for (const Substation& s : m_stations) {
        if (!s.dark() && m_time - s.restoredAt > 1.5f)
            continue;
        if (p.x < s.areaMin.x || p.y < s.areaMin.y || p.x > s.areaMax.x || p.y > s.areaMax.y)
            continue;
        dark = std::max(dark, level(s, m_time));
    }
    for (const BlackoutZone& z : m_lineOutages)
        if (p.x >= z.min.x && p.y >= z.min.y && p.x <= z.max.x && p.y <= z.max.y)
            dark = std::max(dark, z.level);
    return 1.0f - dark;
}

int PowerGrid::feederOf(glm::vec2 p) const
{
    for (const Substation& s : m_stations)
        if (p.x >= s.areaMin.x && p.y >= s.areaMin.y && p.x <= s.areaMax.x && p.y <= s.areaMax.y)
            return s.index;
    return -1;
}

void PowerGrid::blackoutZones(glm::vec2 near, size_t max, std::vector<BlackoutZone>& out) const
{
    out.clear();
    for (const Substation& s : m_stations) {
        const float l = level(s, m_time);
        if (l <= 0.001f)
            continue;
        out.push_back({s.areaMin, s.areaMax, l});
    }
    for (const BlackoutZone& z : m_lineOutages)
        if (z.level > 0.001f)
            out.push_back(z);
    auto distance = [&](const BlackoutZone& z) {
        const glm::vec2 c = glm::clamp(near, z.min, z.max);
        return glm::length(c - near);
    };
    std::sort(out.begin(), out.end(), [&](const BlackoutZone& a, const BlackoutZone& b) { return distance(a) < distance(b); });
    if (out.size() > max)
        out.resize(max);
}

int PowerGrid::yardAt(const glm::vec3& p, float margin) const
{
    for (const Substation& s : m_stations)
        if (glm::length(glm::vec2(p.x, p.z) - s.site->centre) < 40.0f && insideYard(m_world, *s.site, p, margin))
            return s.index;
    return -1;
}

glm::vec3 PowerGrid::transformerWorld(const Substation& s, int k) const
{
    const YardLayout& L = yardLayout();
    return yardToWorld(m_world, *s.site, L.transformers[size_t(k)] + glm::vec3(0.0f, 0.3f + L.transformerHalf.y, 0.0f));
}

void PowerGrid::goDown(Substation& s, bool tripped, float time)
{
    if (s.dark()) {
        // Already down: more damage only means a longer repair.
        s.tripped = s.tripped && tripped;
        return;
    }
    s.state = Substation::State::Down;
    s.tripped = tripped;
    s.downAt = time;
    s.crewDue = time + (tripped ? crewDelayTripped : crewDelayBlown);
    s.crewOnSite = false;
    PowerEvent e;
    e.kind = PowerEvent::Kind::Outage;
    e.substation = s.index;
    e.position = yardToWorld(m_world, *s.site, glm::vec3(0.0f));
    e.text = std::string("Blackout: ") + s.def->district + " has lost power (" + s.def->name + ")";
    m_events.push_back(e);
    advanceSequence(s.index, time);
}

void PowerGrid::bringUp(Substation& s, float time)
{
    s.state = Substation::State::Online;
    s.tripped = false;
    s.transformer.fill(100.0f);
    s.fire.fill(0.0f);
    s.restoredAt = time;
    s.repairLeft = 0.0f;
    PowerEvent e;
    e.kind = PowerEvent::Kind::Restored;
    e.substation = s.index;
    e.position = yardToWorld(m_world, *s.site, glm::vec3(0.0f));
    e.text = std::string(kUtilityName) + " has restored power to " + s.def->district;
    m_events.push_back(e);
}

void PowerGrid::advanceSequence(int index, float time)
{
    (void)time;
    if (m_unit0)
        return;
    const auto& order = sequenceOrder();
    PowerEvent e;
    e.substation = index;
    if (order[size_t(m_sequence)] == index) {
        ++m_sequence;
        e.kind = PowerEvent::Kind::SequenceStep;
        e.value = m_sequence;
        // Nothing says it out loud: a hum from the lake, heard only by those who know.
        e.text = m_sequence < 11 ? "Somewhere across the lake, something hums." : "";
        if (m_sequence >= 11) {
            m_unit0 = true;
            e.kind = PowerEvent::Kind::Unit0Unsealed;
            e.text = "Kaskaw Point: a seal that was never on any blueprint has opened. Unit 0 is awake.";
            e.position = glm::vec3(shytown::toWorld(kReactorMap, m_world.origin()).x, 0.0f,
                                   shytown::toWorld(kReactorMap, m_world.origin()).y);
        }
    } else {
        if (m_sequence == 0)
            return;
        // Wrong one: back to the start (unless it was the first one, then that's step one).
        m_sequence = order[0] == index ? 1 : 0;
        e.kind = PowerEvent::Kind::SequenceReset;
        e.value = m_sequence;
    }
    m_events.push_back(e);
}

void PowerGrid::bulletHit(const glm::vec3& point, float damage, float time)
{
    const YardLayout& L = yardLayout();
    for (Substation& s : m_stations) {
        if (glm::length(glm::vec2(point.x, point.z) - s.site->centre) > 30.0f)
            continue;
        const glm::vec3 l = worldToYard(m_world, *s.site, point);
        for (int k = 0; k < YardLayout::kTransformers; ++k) {
            const glm::vec3 c = L.transformers[size_t(k)];
            const glm::vec3 d = l - c;
            if (std::abs(d.x) > L.transformerHalf.x + 1.0f || std::abs(d.z) > L.transformerHalf.z + 0.4f || d.y < 0.2f ||
                d.y > L.transformerHalf.y * 2.0f + 2.0f)
                continue;
            float& hp = s.transformer[size_t(k)];
            if (hp <= 0.0f)
                continue;
            // The tank is thick steel; the porcelain bushings on top are what really break.
            const bool bushing = d.y > L.transformerHalf.y * 2.0f + 0.35f;
            hp -= damage * (bushing ? 2.2f : 0.6f);
            PowerEvent spark;
            spark.kind = PowerEvent::Kind::Spark;
            spark.substation = s.index;
            spark.position = point;
            m_events.push_back(spark);
            if (hp <= 0.0f) {
                hp = 0.0f;
                s.fire[size_t(k)] = 45.0f;
                PowerEvent e;
                e.kind = PowerEvent::Kind::Explosion;
                e.substation = s.index;
                e.position = transformerWorld(s, k);
                e.value = k;
                m_events.push_back(e);
                goDown(s, false, time);
            }
            return;
        }
    }
}

void PowerGrid::blast(const glm::vec3& centre, float radius, float strength, float time)
{
    for (Substation& s : m_stations) {
        if (glm::length(glm::vec2(centre.x, centre.z) - s.site->centre) > radius + 25.0f)
            continue;
        for (int k = 0; k < YardLayout::kTransformers; ++k) {
            float& hp = s.transformer[size_t(k)];
            if (hp <= 0.0f)
                continue;
            const float d = glm::length(transformerWorld(s, k) - centre);
            if (d > radius)
                continue;
            hp -= strength * 12.0f * (1.0f - d / radius);
            if (hp <= 0.0f) {
                hp = 0.0f;
                s.fire[size_t(k)] = 45.0f;
                PowerEvent e;
                e.kind = PowerEvent::Kind::Explosion;
                e.substation = s.index;
                e.position = transformerWorld(s, k);
                e.value = k;
                m_events.push_back(e);
                goDown(s, false, time);
            }
        }
    }
}

void PowerGrid::knockOut(int index, bool blow, float time)
{
    if (index < 0 || index >= int(m_stations.size()))
        return;
    Substation& s = m_stations[size_t(index)];
    if (blow) {
        s.transformer[1] = 0.0f;
        s.fire[1] = 45.0f;
        PowerEvent e;
        e.kind = PowerEvent::Kind::Explosion;
        e.substation = index;
        e.position = transformerWorld(s, 1);
        e.value = 1;
        m_events.push_back(e);
    }
    goDown(s, !blow, time);
}

void PowerGrid::restore(int index, float time)
{
    if (index < 0 || index >= int(m_stations.size()))
        return;
    bringUp(m_stations[size_t(index)], time);
}

void PowerGrid::stepGate(Substation& s, const glm::vec3& player, redline::physics::PhysicsWorld* physics)
{
    if (!physics)
        return;
    const bool near = glm::length(glm::vec2(player.x, player.z) - s.site->centre) < 120.0f;
    const bool want = near && !s.gateOpen;
    if (want && s.gateBody.IsInvalid()) {
        const YardLayout& L = yardLayout();
        const glm::vec3 c = yardToWorld(m_world, *s.site, L.gate + glm::vec3(0.0f, 1.3f, 0.0f));
        JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3(L.gateHalfWidth, 1.3f, 0.08f), 0.02f);
        s.gateBody = physics->addStatic(shape, c, glm::angleAxis(s.site->yaw, glm::vec3(0, 1, 0)));
    } else if (!want && !s.gateBody.IsInvalid()) {
        physics->removeAndDestroy(s.gateBody);
        s.gateBody = JPH::BodyID();
    }
}

void PowerGrid::stepCrew(Substation& s, const glm::vec3& player, TrafficSystem* traffic, PedestrianSystem* people, float time,
                         float dt)
{
    const glm::vec3 gate = yardToWorld(m_world, *s.site, yardLayout().gate + glm::vec3(0.0f, 0.0f, 7.0f));
    const float playerDist = glm::length(glm::vec2(player.x, player.z) - s.site->centre);
    auto dropCrew = [&] {
        if (people)
            for (uint32_t id : s.crew)
                if (Pedestrian* p = people->find(id))
                    p->keep = false, p->state = p->state == Pedestrian::State::Responding ? Pedestrian::State::Walking : p->state;
        s.crew.clear();
        if (traffic && s.truck) {
            if (TrafficAgent* a = traffic->findAgent(s.truck)) {
                a->orders.active = false; // drives off (and is tidied away with the traffic)
                a->hold = false;
                if (playerDist > 200.0f)
                    traffic->removeAgent(s.truck);
            }
        }
        s.truck = 0;
        s.crewOnSite = false;
    };

    if (s.state == Substation::State::Online) {
        if (!s.crew.empty() || s.truck)
            dropCrew();
        return;
    }
    if (s.state == Substation::State::Down) {
        if (time < s.crewDue)
            return;
        s.state = Substation::State::Repairing;
        s.repairLeft = s.tripped ? repairTripped : repairPerTransformer * float(std::max(1, s.blownTransformers()));
        if (traffic && people && playerDist < kCrewRange) {
            // A truck turns up on a street a couple of blocks away and drives to the gate.
            const glm::vec2 c = s.site->centre;
            glm::vec2 away = glm::vec2(player.x, player.z) - c;
            if (glm::length(away) < 1.0f)
                away = {1.0f, 0.0f};
            const glm::vec2 from = c + glm::normalize(glm::vec2(-away.y, away.x)) * 230.0f;
            if (TrafficAgent* a = traffic->spawnService(m_world, truckModel(), 0x00f0f0f0u + uint32_t(s.index), from, c,
                                                        kCrewUnitBase | uint32_t(++m_crewUnits))) {
                s.truck = a->id;
                a->orders.stopShort = 2.0f;
                a->lightsOn = false;
                traffic->setDestination(m_world, *a, {gate.x, gate.z});
            }
        }
        PowerEvent e;
        e.kind = PowerEvent::Kind::Outage;
        e.substation = s.index;
        e.value = 1; // (a crew on the way: not a new outage)
        e.text = std::string(kUtilityName) + " crew on the way to " + s.def->name + ", " + s.def->district;
        m_events.push_back(e);
        return;
    }

    // Repairing.
    bool working = s.truck == 0; // no truck acted out: the clock does it
    if (s.truck && traffic) {
        TrafficAgent* a = traffic->findAgent(s.truck);
        if (!a) {
            s.truck = 0; // lost it (taken off the road): carry on on the clock
            working = true;
        } else {
            const float toGate = glm::length(glm::vec2(a->position.x - gate.x, a->position.z - gate.z));
            if (!s.crewOnSite && (a->arrived || toGate < 9.0f) && people) {
                a->hold = true;
                s.crewOnSite = true;
                const YardLayout& L = yardLayout();
                const glm::vec3 spots[2] = {L.crewSpot, L.cabinet + glm::vec3(0.0f, 0.0f, 0.6f)};
                for (int k = 0; k < 2; ++k) {
                    const glm::vec3 feet = glm::vec3(a->position.x, 0.0f, a->position.z) + glm::vec3(float(k) * 1.2f - 0.6f, 0.0f, 0.0f);
                    Pedestrian* p = people->spawnResponder(m_world, Pedestrian::Role::Civilian, responderLook(ResponderLook::Lineworker),
                                                           feet, a->yaw, kCrewUnitBase);
                    if (!p)
                        continue;
                    const glm::vec3 goal = yardToWorld(m_world, *s.site, spots[k]);
                    p->orders.goal = {goal.x, goal.z};
                    p->orders.hasGoal = true;
                    p->orders.speed = 1.5f;
                    p->orders.arriveWithin = 0.6f;
                    p->orders.face = k == 0 ? transformerWorld(s, 1) : yardToWorld(m_world, *s.site, L.cabinet + glm::vec3(0, 1, -1));
                    p->orders.hasFace = true;
                    s.crew.push_back(p->id);
                }
                s.gateOpen = true; // they have the key
            }
            if (s.crewOnSite && people) {
                int atWork = 0;
                for (uint32_t id : s.crew) {
                    Pedestrian* p = people->find(id);
                    if (!p || p->state != Pedestrian::State::Responding)
                        continue;
                    if (p->atGoal()) {
                        p->orders.action = p == people->find(s.crew.front()) ? Pedestrian::Action::Kneel : Pedestrian::Action::Radio;
                        ++atWork;
                    }
                }
                working = atWork > 0;
                if (atWork == 0) {
                    bool anyLeft = false;
                    for (uint32_t id : s.crew)
                        if (Pedestrian* p = people->find(id); p && p->state == Pedestrian::State::Responding)
                            anyLeft = true;
                    if (!anyLeft && glm::length(glm::vec2(a->position.x, a->position.z) - glm::vec2(gate.x, gate.z)) < 15.0f) {
                        // Scared off: they'll be back later (the clock carries on slowly).
                        s.repairLeft -= dt * 0.25f;
                    }
                }
            }
        }
    }
    // The fires burn out on their own; nobody works on a burning transformer.
    for (float f : s.fire)
        if (f > 0.0f)
            working = false;
    if (working)
        s.repairLeft -= dt;
    if (s.repairLeft <= 0.0f) {
        dropCrew();
        bringUp(s, time);
    }
}

void PowerGrid::step(const PowerInput& in, const glm::vec3& player, bool onFoot, TrafficSystem* traffic, PedestrianSystem* people,
                     redline::physics::PhysicsWorld* physics, float time, float dt)
{
    m_time = time;
    m_prompt = {};
    const YardLayout& L = yardLayout();
    int actionStation = -1, action = -1; // 0 cut the padlock, 1 trip the breakers
    for (Substation& s : m_stations) {
        for (float& f : s.fire)
            f = std::max(0.0f, f - dt);
        stepGate(s, player, physics);
        stepCrew(s, player, traffic, people, time, dt);
        if (!onFoot || glm::length(glm::vec2(player.x, player.z) - s.site->centre) > 25.0f)
            continue;
        const glm::vec3 l = worldToYard(m_world, *s.site, player);
        if (!s.gateOpen && std::abs(l.x - L.gate.x) < L.gateHalfWidth && l.z > L.gate.z - 0.3f && l.z < L.gate.z + 1.8f) {
            actionStation = s.index;
            action = 0;
        } else if (glm::length(glm::vec2(l.x - L.cabinet.x, l.z - L.cabinet.z)) < 1.4f && l.z > L.cabinet.z - 0.5f) {
            if (s.state == Substation::State::Online) {
                actionStation = s.index;
                action = 1;
            } else {
                m_prompt.text = s.state == Substation::State::Repairing ? "The crew is resetting the breakers"
                                                                       : "Breakers tripped. " + std::string(s.def->district) + " is dark";
            }
        }
    }
    if (actionStation < 0) {
        m_hold = 0.0f;
        m_holdStation = -1;
        return;
    }
    if (actionStation != m_holdStation || action != m_holdAction) {
        m_hold = 0.0f;
        m_holdStation = actionStation;
        m_holdAction = action;
    }
    const float need = action == 0 ? kGateCutSeconds : kTripSeconds;
    if (in.interactHeld)
        m_hold += dt;
    else
        m_hold = 0.0f;
    m_prompt.text = action == 0 ? "Hold E: cut the padlock" : "Hold E: trip the breakers";
    m_prompt.progress = m_hold > 0.0f ? std::min(1.0f, m_hold / need) : -1.0f;
    if (m_hold >= need) {
        Substation& s = m_stations[size_t(actionStation)];
        m_hold = 0.0f;
        PowerEvent e;
        e.substation = s.index;
        e.position = player;
        if (action == 0) {
            s.gateOpen = true;
            e.kind = PowerEvent::Kind::GateCut;
            e.text = "Padlock cut";
            m_events.push_back(e);
        } else {
            e.kind = PowerEvent::Kind::Tripped;
            e.text = "Breakers tripped";
            m_events.push_back(e);
            goDown(s, true, time);
        }
    }
}

std::vector<PowerEvent> PowerGrid::takeEvents()
{
    std::vector<PowerEvent> out;
    out.swap(m_events);
    return out;
}

void PowerGrid::save(std::ostream& f) const
{
    f << "power sequence " << m_sequence << " unit0 " << (m_unit0 ? 1 : 0) << "\n";
}

bool PowerGrid::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string tag, key;
    in >> tag;
    if (tag != "power")
        return false;
    while (in >> key) {
        if (key == "sequence")
            in >> m_sequence;
        else if (key == "unit0") {
            int u = 0;
            in >> u;
            m_unit0 = u != 0;
        }
    }
    m_sequence = std::clamp(m_sequence, 0, 11);
    return true;
}

} // namespace sandbox::power
