// Ending a car chase: see PursuitTactics.h. First the geometry, then the
// parts of EmergencyServices that put real units to work with it: the PIT,
// the roadblock and its spike strip, and boxing in a car that has stopped.

#include "PursuitTactics.h"

#include "Places.h"
#include "Services.h"
#include "../CarModels.h"
#include "../Random.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

namespace pursuit {

float sideOf(const Body& target, glm::vec2 point)
{
    const float across = glm::dot(point - target.position, rightOf(target.forward));
    // Right behind: the left, since a car in its own lane has more road on that side.
    return across > 0.5f ? 1.0f : -1.0f;
}

PitPlan pitApproach(const Body& cruiser, const Body& target, float side)
{
    const glm::vec2 f = target.forward, r = rightOf(f);
    const glm::vec2 rel = cruiser.position - target.position;
    const float along = glm::dot(rel, f), across = glm::dot(rel, r);
    const float clear = target.halfWidth + cruiser.halfWidth;
    const float wantAcross = side * (clear + 0.35f);
    // Front bumper level with the car's rear wheel.
    const float wantAlong = -target.halfLength * 0.45f - cruiser.halfLength;
    PitPlan p;
    p.along = wantAlong - along;
    p.across = std::abs(wantAcross - across);
    float go = p.along;
    if (side * across < clear && along < wantAlong + 1.0f)
        go = std::min(go, -target.halfLength - cruiser.halfLength - 1.2f - along); // still behind it: stay off its bumper
    const float targetSpeed = glm::dot(target.velocity, f);
    p.speed = std::max(0.0f, targetSpeed + std::clamp(go * 0.9f, -5.0f, 7.0f));
    const float look = std::clamp(4.0f + targetSpeed * 0.5f, 5.0f, 14.0f);
    p.aim = target.position + r * wantAcross + f * (along + look);
    p.inPosition = std::abs(p.along) < 1.0f && p.across < 0.6f && glm::dot(cruiser.forward, f) > 0.96f;
    return p;
}

PitPlan pitStrike(const Body& cruiser, const Body& target, float side)
{
    const glm::vec2 f = target.forward, r = rightOf(f);
    PitPlan p;
    p.aim = cruiser.position + f * 5.0f - r * (side * 2.6f);
    p.speed = glm::dot(target.velocity, f) + 2.0f;
    return p;
}

BlockPoint blockPoint(const World& w, glm::vec2 position, glm::vec2 velocity, int blocks)
{
    BlockPoint out;
    if (glm::length(velocity) < 1.0f || blocks < 1)
        return out;
    const Heading h = std::abs(velocity.x) > std::abs(velocity.y) ? (velocity.x > 0.0f ? Heading::PosX : Heading::NegX)
                                                                   : (velocity.y > 0.0f ? Heading::PosZ : Heading::NegZ);
    const glm::vec2 d = headingDir(h);
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = (position - w.origin() - glm::vec2(rw * 0.5f)) / pitch;
    // On the road that runs this way, not cutting across a park or a car park.
    const float off = alongX(h) ? rel.y - std::round(rel.y) : rel.x - std::round(rel.x);
    if (std::abs(off) * pitch > rw * 0.75f)
        return out;
    auto behind = [](float v, float way) { return way > 0.0f ? int(std::floor(v)) : int(std::ceil(v)); };
    int lx = alongX(h) ? behind(rel.x, d.x) : int(std::round(rel.x));
    int lz = alongX(h) ? int(std::round(rel.y)) : behind(rel.y, d.y);
    for (int i = 0; i < blocks; ++i) {
        if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
            return out;
        step(lx, lz, h);
    }
    if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
        return out; // the road ends (or turns) there: they'd be gone down a side street
    // Just past the junction, where nobody's allowed to park.
    out.centre = streets::junctionCentre(w, lx, lz) + d * (rw * 0.5f + 4.5f);
    out.travel = d;
    out.distance = glm::dot(out.centre - position, d);
    out.found = true;
    return out;
}

Slot blockSlot(const World& w, const BlockPoint& at, int slot)
{
    const glm::vec2 r = rightOf(at.travel);
    const float side = slot % 2 == 0 ? 1.0f : -1.0f;
    Slot s;
    s.position = at.centre + r * (side * w.roadWidth() * 0.25f) + at.travel * (float(slot / 2) * 7.0f);
    const glm::vec2 nose = glm::normalize(-r * (side * 0.87f) - at.travel * 0.5f);
    s.yaw = std::atan2(nose.x, nose.y);
    return s;
}

bool crosses(glm::vec2 p0, glm::vec2 p1, glm::vec2 a, glm::vec2 b)
{
    auto turn = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    const glm::vec2 m = p1 - p0, s = b - a;
    const float den = turn(m, s);
    if (std::abs(den) < 1e-9f)
        return false;
    const float t = turn(a - p0, s) / den, u = turn(a - p0, m) / den;
    return t >= 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f;
}

float SpikeStrip::out(float time) const
{
    const float thrown = std::clamp((time - thrownAt) / kThrow, 0.0f, 1.0f);
    const float pulled = pulledAt < 0.0f ? 0.0f : std::clamp((time - pulledAt) / kThrow, 0.0f, 1.0f);
    return std::min(thrown, 1.0f - pulled);
}

glm::vec2 SpikeStrip::tip(float time) const { return from + (to - from) * out(time); }

} // namespace pursuit

using namespace redline::physics;
using Task = EmergencyServices::CrewState::Task;

namespace {

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }

glm::vec2 forwardOf(const glm::quat& q)
{
    const glm::vec3 f = q * glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec2 d{f.x, f.z};
    return glm::length(d) > 0.1f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
}

pursuit::Body bodyOf(const Car& c, const CarModelData& m)
{
    pursuit::Body b;
    b.position = xz(c.current.position);
    b.forward = forwardOf(c.current.rotation);
    b.velocity = xz(c.vehicle->state().velocity);
    b.halfLength = m.halfExtents.z;
    b.halfWidth = m.halfExtents.x;
    return b;
}

} // namespace

// ---- The PIT ---------------------------------------------------------------------------

void EmergencyServices::stepPit(const World& w, TrafficSystem& traffic, const PedestrianSystem& people, const PlayerStatus& player, float time,
                                float dt, ServiceEvents& out)
{
    // Steering orders last one step; whoever is doing the PIT gets new ones below.
    for (const auto& u : m_units)
        if (TrafficAgent* a = u->kind == UnitKind::Police ? traffic.findAgent(u->agent) : nullptr)
            a->orders.steer = false;

    // Did the last one work? Judged a moment after the nudge.
    if (m_pit.judgeAt > 0.0f && time >= m_pit.judgeAt) {
        m_pit.judgeAt = -1.0f;
        if (player.car && player.car->id == m_pit.carId) {
            const float turned = glm::dot(forwardOf(player.car->current.rotation), m_pit.headingBefore);
            m_pit.lastSpun = turned < 0.64f; // 50 degrees round
            if (m_pit.lastSpun) {
                ++m_pit.spun;
                say(out, "Police PIT: you've been spun round");
                for (const auto& u : m_units)
                    if (u->id == m_pit.lastUnit)
                        unitSays(time, *u, callsign(*u) + radio::pick(m_radioSeed++, {", PIT successful, he's spun out. Box him in!",
                                                                                     ", good PIT, vehicle's spun. Move in!"}), true);
            }
        }
    }

    auto drop = [&](float wait) {
        m_pit.unit = 0;
        m_pit.stage = PitState::Stage::None;
        m_pit.nextAt = time + wait;
    };
    const bool on = tactics && m_wanted.active() && m_wanted.hot(time) && m_wanted.stars() >= 2 && player.car;
    if (!on) {
        if (m_pit.unit)
            drop(3.0f);
        return;
    }
    const bool noLimits = m_wanted.stars() >= 5;
    const float speed = glm::length(xz(player.velocity));
    const float cap = noLimits ? pursuit::kPitSpeedCapFiveStars : pursuit::kPitSpeedCap;
    const pursuit::Body target = bodyOf(*player.car, m_models[size_t(player.car->model)]);

    if (!m_pit.unit) {
        if (time < m_pit.nextAt || speed < pursuit::kPitSlowest || speed > cap)
            return;
        // The closest cruiser right behind.
        float best = 16.0f;
        for (const auto& u : m_units) {
            const TrafficAgent* a = traffic.findAgent(u->agent);
            if (u->kind != UnitKind::Police || u->k9 || u->phase != ServiceUnit::Phase::Pursuit || u->incident != 0 || u->patrol || !a || !a->car ||
                u->chaseRole == ServiceUnit::ChaseRole::Intercept || u->chaseRole == ServiceUnit::ChaseRole::Parallel ||
                a->mode != TrafficAgent::Mode::Driving)
                continue;
            const glm::vec2 rel = xz(a->car->current.position) - target.position;
            const float d = glm::length(rel);
            if (d < best && glm::dot(rel, target.forward) < 0.0f && glm::dot(forwardOf(a->car->current.rotation), target.forward) > 0.85f) {
                best = d;
                m_pit.unit = u->id;
                m_pit.side = pursuit::sideOf(target, xz(a->car->current.position));
            }
        }
        if (!m_pit.unit)
            return;
        m_pit.stage = PitState::Stage::Approach;
        m_pit.since = time;
        m_pit.ready = 0.0f;
        if (time - m_pit.lastOnAir > 25.0f) {
            m_pit.lastOnAir = time;
            for (const auto& u : m_units)
                if (u->id == m_pit.unit)
                    unitSays(time, *u, callsign(*u) + radio::pick(m_radioSeed++, {", I'm in position, going for the PIT.", ", setting up a PIT. Give me room.",
                                                                                 ", attempting a PIT maneuver."}), true);
        }
    }

    ServiceUnit* u = nullptr;
    for (const auto& q : m_units)
        if (q->id == m_pit.unit)
            u = q.get();
    TrafficAgent* a = u ? traffic.findAgent(u->agent) : nullptr;
    if (!a || !a->car || u->phase != ServiceUnit::Phase::Pursuit) {
        drop(4.0f);
        return;
    }
    const pursuit::Body cruiser = bodyOf(*a->car, m_models[size_t(a->model)]);
    if (m_pit.stage == PitState::Stage::Approach) {
        if (time - m_pit.since > 7.0f || speed > cap + 2.0f || speed < pursuit::kPitSlowest * 0.6f ||
            glm::length(cruiser.position - target.position) > 24.0f) {
            drop(3.0f);
            return;
        }
        const pursuit::PitPlan p = pursuit::pitApproach(cruiser, target, m_pit.side);
        a->orders.steer = true;
        a->orders.steerAt = p.aim;
        a->orders.steerSpeed = p.speed;
        // Nobody on foot where the car would end up, short of five stars.
        bool bystander = false;
        if (!noLimits)
            for (const auto& q : people.people())
                if (q->role == Pedestrian::Role::Civilian && !q->hidden &&
                    glm::length(xz(q->position) - target.position - target.velocity * 0.9f) < 7.0f)
                    bystander = true;
        m_pit.ready = p.inPosition && !bystander ? m_pit.ready + dt : 0.0f;
        if (m_pit.ready > 0.2f) {
            m_pit.stage = PitState::Stage::Strike;
            m_pit.since = time;
            m_pit.headingBefore = target.forward;
            m_pit.carId = player.car->id;
            m_pit.lastUnit = u->id;
            ++m_pit.strikes;
        }
    } else if (m_pit.stage == PitState::Stage::Strike) {
        if (time - m_pit.since > 0.9f) {
            m_pit.judgeAt = time + 1.0f;
            drop(8.0f);
            return;
        }
        const pursuit::PitPlan p = pursuit::pitStrike(cruiser, target, m_pit.side);
        a->orders.steer = true;
        a->orders.steerAt = p.aim;
        a->orders.steerSpeed = p.speed;
    }
    (void)w;
}

// ---- Spike strips ------------------------------------------------------------------------

uint32_t EmergencyServices::throwSpikes(const World& w, glm::vec2 from, glm::vec2 to, float time, uint32_t unit)
{
    pursuit::SpikeStrip s;
    s.id = m_nextStrip++;
    s.unit = unit;
    s.from = from;
    s.to = to;
    s.height = streets::roadHeight(w, (from + to) * 0.5f);
    s.thrownAt = time;
    m_strips.push_back(s);
    return s.id;
}

void EmergencyServices::pullSpikes(uint32_t id, float time)
{
    for (pursuit::SpikeStrip& s : m_strips)
        if (s.id == id && s.pulledAt < 0.0f)
            s.pulledAt = time;
}

void EmergencyServices::stepSpikes(CarSystem& cars, const PlayerStatus& player, float time, ServiceEvents& out)
{
    // Wheels rolling over a strip pick up quills: anybody's, the police cars' too.
    for (const pursuit::SpikeStrip& s : m_strips) {
        if (s.out(time) < 0.05f)
            continue;
        const glm::vec2 tip = s.tip(time);
        for (const auto& c : cars.cars()) {
            if (glm::length(xz(c->current.position) - (s.from + s.to) * 0.5f) > 25.0f || std::abs(c->current.position.y - s.height) > 3.0f)
                continue;
            for (int k = 0; k < 4; ++k) {
                if (!c->wheels[size_t(k)].onGround || c->vehicle->flat(k) || c->vehicle->wheelDetached(k) ||
                    !pursuit::crosses(xz(c->previousWheels[size_t(k)].position), xz(c->wheels[size_t(k)].position), s.from, tip))
                    continue;
                const bool leaking = std::any_of(m_leaks.begin(), m_leaks.end(),
                                                 [&](const pursuit::TyreLeak& l) { return l.carId == c->id && l.wheel == k; });
                if (leaking)
                    continue;
                // Quills let the air out at a steady rate: each tyre lasts a few seconds more.
                Random rng(hashOf(s.id, c->id, uint64_t(k)));
                m_leaks.push_back({c->id, k, time + rng.range(3.0f, 8.0f)});
                if (player.car == c.get() && time - m_lastSpiked > 5.0f) {
                    m_lastSpiked = time;
                    ++m_spiked;
                    say(out, "Spike strip! Your tyres are going down");
                    for (const auto& u : m_units)
                        if (u->id == s.unit)
                            unitSays(time + 0.3f, *u, callsign(*u) + radio::pick(m_radioSeed++, {", good hit on the spikes! He's losing his tyres.",
                                                                                                ", spikes deployed, good strike. Tyres are going."}), true);
                }
            }
        }
    }
    for (size_t i = 0; i < m_leaks.size();) {
        if (time < m_leaks[i].flatAt) {
            ++i;
            continue;
        }
        for (const auto& c : cars.cars())
            if (c->id == m_leaks[i].carId && !c->vehicle->flat(m_leaks[i].wheel)) {
                c->vehicle->deflate(m_leaks[i].wheel); // the quills have let it all out: flat, no bang
                out.tyresGone.push_back({c->id, c->wheels[size_t(m_leaks[i].wheel)].position});
            }
        m_leaks.erase(m_leaks.begin() + std::ptrdiff_t(i));
    }
    m_strips.erase(std::remove_if(m_strips.begin(), m_strips.end(),
                                  [&](const pursuit::SpikeStrip& s) { return s.pulledAt >= 0.0f && time > s.pulledAt + pursuit::SpikeStrip::kThrow; }),
                   m_strips.end());
}

// ---- The roadblock -------------------------------------------------------------------------

void EmergencyServices::assignToBlock(const World& w, TrafficSystem& traffic, ServiceUnit& u)
{
    u.phase = ServiceUnit::Phase::Blocking;
    u.phaseTime = 0.0f;
    u.blockSlot = int(m_block.units.size());
    m_block.units.push_back(u.id);
    u.chaseRole = ServiceUnit::ChaseRole::Lead; // (a roadblock beats cutting them off)
    u.roleInPlace = false;
    if (TrafficAgent* a = traffic.findAgent(u.agent)) {
        a->hold = false;
        a->orders.parkAcross = false;
        a->orders.chase = false;
        traffic.setDestination(w, *a, m_block.at.centre, true);
    }
}

void EmergencyServices::endRoadblock(float time)
{
    if (!m_block.active)
        return;
    if (m_block.strip)
        pullSpikes(m_block.strip, time);
    m_block.active = false;
    m_block.nextAt = time + (m_wanted.stars() >= 5 ? 15.0f : 25.0f);
    for (auto& u : m_units)
        if (u->phase == ServiceUnit::Phase::Blocking)
            u->leavingBlock = true; // police(): crew back in, then after the suspect
}

void EmergencyServices::stepRoadblock(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time, ServiceEvents& out)
{
    using P = ServiceUnit::Phase;
    const glm::vec2 at = xz(player.feet), v = xz(player.velocity);
    const float speed = glm::length(v);
    const int stars = m_wanted.stars();

    if (!m_block.active) {
        if (!tactics || stars < 3 || !m_wanted.active() || !m_wanted.hot(time) || !player.car || speed < 8.0f ||
            m_mode == DispatchMode::Down) {
            m_block.lookAt = 0;
            m_block.lone = false;
            return;
        }
        if (time < m_block.nextAt)
            return;
        // Far enough ahead that a car still on its way can be there first.
        const int want = stars >= 4 && !m_block.lone ? 2 : 1;
        // One junction at a time, a tenth of a second apart: each needs routes worked
        // out across the whole map, and all ten at once would drop a frame.
        {
            const int blocks = std::max(m_block.lookAt, 3);
            const pursuit::BlockPoint p = pursuit::blockPoint(w, at, v, blocks);
            if (!p.found || blocks > 12) {
                m_block.lookAt = 0;
                m_block.lone = want > 1; // no two cars can: would one, across the suspect's own lanes?
                m_block.nextAt = time + (m_block.lone ? 0.1f : 1.0f); // nothing suits: look again in a second
                return;
            }
            m_block.lookAt = blocks + 1;
            const float suspect = p.distance / std::max(speed + 3.0f, 17.0f); // (they may well speed up)
            constexpr float kSetUp = 9.0f; // seconds
            std::vector<std::pair<float, ServiceUnit*>> able;
            for (const auto& u : m_units) {
                const TrafficAgent* a = traffic.findAgent(u->agent);
                if (u->kind != UnitKind::Police || u->k9 || u->patrol || u->incident != 0 || u->phase != P::Driving || u->crewOut || !a || a->car ||
                    a->mode != TrafficAgent::Mode::Driving)
                    continue; // (a car you can already see stays on the chase)
                // Even flat out in a straight line it's too far: no need for a route.
                if (glm::length(glm::vec2(a->position.x, a->position.z) - p.centre) / 20.0f + kSetUp < suspect)
                    able.push_back({0.0f, u.get()});
            }
            if (int(able.size()) < want) {
                m_block.nextAt = time; // cost nothing: on to the next one
                return;
            }
            m_block.nextAt = time + 0.1f;
            // Sirens beat the limits driveTime() assumes but slow for every junction, so it comes out
            // about even. Then they need time to swing across the road and get out.
            for (auto& [seconds, u] : able)
                seconds = traffic.driveTime(w, *traffic.findAgent(u->agent), p.centre) + kSetUp;
            std::erase_if(able, [&](const auto& c) { return c.first >= suspect; });
            if (int(able.size()) < want)
                return;
            std::sort(able.begin(), able.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            // Six stars: the Guard closes the road itself if two of its trucks can make it, three
            // across where it has them. Soldiers don't carry spikes: they shoot.
            bool army = false;
            int count = want;
            if (stars >= WantedLevel::kArmyStars) {
                std::vector<std::pair<float, ServiceUnit*>> guard;
                for (const auto& c : able)
                    if (c.second->army)
                        guard.push_back(c);
                if (guard.size() >= 2) {
                    able = std::move(guard);
                    army = true;
                    count = std::min<int>(3, int(able.size()));
                }
            }
            m_block.lookAt = 0;
            m_block.lone = false;
            m_block.active = true;
            m_block.at = p;
            m_block.units.clear();
            m_block.spikes = !army;
            m_block.army = army;
            m_block.orderedAt = time;
            m_block.recheckAt = time + 1.0f;
            m_block.awaySince = -1.0f;
            m_block.strip = 0;
            m_block.set = false;
            for (int i = 0; i < count; ++i)
                assignToBlock(w, traffic, *able[size_t(i)].second);
            const std::string place = services::radioPlace(w, {p.centre.x, 0.0f, p.centre.y});
            if (army) {
                dispatchSays(time + 0.3f, radio::pick(m_radioSeed++, {"Guard units, close the road, ", "National Guard, block him off, "}) + place +
                                              ". Weapons free.", true);
                return;
            }
            dispatchSays(time + 0.3f, callsign(*able[0].second) + (want > 1 ? " and " + callsign(*able[1].second) : std::string()) +
                                          radio::pick(m_radioSeed++, {", get ahead of him and set up a roadblock, ", ", I need a roadblock, "}) + place +
                                          ". Spikes are authorized.", true);
            return;
        }
        return;
    }

    // Is anyone still on it, and is the suspect still coming?
    int there = 0;
    for (uint32_t id : m_block.units)
        for (const auto& u : m_units)
            if (u->id == id && u->phase == P::Blocking)
                if (const TrafficAgent* a = traffic.findAgent(u->agent))
                    there += a->hold ? 1 : 0;
    if (there > 0 && there == int(m_block.units.size()) && !m_block.set) {
        m_block.set = true;
        ++m_block.setUp;
        m_block.armySetUp += m_block.army ? 1 : 0;
        for (const auto& u : m_units)
            if (u->id == m_block.units.front())
                unitSays(time, *u, callsign(*u) + (m_block.army ? radio::pick(m_radioSeed++, {", road's closed. We're set.", ", blocking position set, weapons up."})
                                                                : radio::pick(m_radioSeed++, {", roadblock's set.", ", we're in position, road is blocked."})));
    }
    if (m_block.staged)
        return; // laid out by a check or the dev menu: it stays until it's cleared

    // Still on their way: can they still get there first? (Held up at a junction, or the
    // suspect sped up.) If not, the dispatcher calls it off: better no block than a car
    // swinging across the road just as he arrives.
    if (!m_block.set && time >= m_block.recheckAt && player.car) {
        m_block.recheckAt = time + 1.0f;
        const float comingIn = -glm::dot(at - m_block.at.centre, m_block.at.travel);
        if (comingIn > 0.0f && glm::dot(v, m_block.at.travel) > 2.0f) {
            const float suspect = comingIn / std::max(speed + 3.0f, 17.0f);
            const ServiceUnit* slowest = nullptr;
            for (uint32_t id : m_block.units)
                for (const auto& u : m_units)
                    if (u->id == id && u->phase == P::Blocking && !u->leavingBlock)
                        if (const TrafficAgent* a = traffic.findAgent(u->agent); a && !a->hold) {
                            // (Parking across already: a few seconds to finish. Otherwise the drive
                            // and the whole swing across, with some to spare.)
                            const float need = a->orders.parkAcross ? 4.0f : (traffic.driveTime(w, *a, m_block.at.centre) + 6.0f) * 1.25f;
                            if (need > suspect)
                                slowest = u.get();
                        }
            if (slowest) {
                unitSays(time, *slowest, callsign(*slowest) + radio::pick(m_radioSeed++, {", I'm not going to make that roadblock. Staying on him.",
                                                                                         ", he'll be past before I'm set up. Cancel the block."}));
                ++m_block.calledOff;
                endRoadblock(time);
                m_block.nextAt = time + 10.0f; // (then look again, further on)
                return;
            }
        }
    }

    const glm::vec2 rel = at - m_block.at.centre;
    const float ahead = -glm::dot(rel, m_block.at.travel); // metres the suspect still has to come
    const float aside = std::abs(glm::dot(rel, rightOf(m_block.at.travel)));
    const bool passed = ahead < -10.0f && ahead > -60.0f && aside < 25.0f;
    const bool coming = player.car && m_wanted.hot(time) && ahead > -10.0f && aside < w.roadWidth() && glm::dot(v, m_block.at.travel) > -2.0f;
    if (coming)
        m_block.awaySince = -1.0f;
    else if (m_block.awaySince < 0.0f)
        m_block.awaySince = time;
    const bool gone = !coming && time - m_block.awaySince > (passed ? 0.5f : 5.0f);
    if (!m_wanted.active() || gone || time - m_block.orderedAt > 90.0f) {
        if (m_wanted.active() && m_block.set) {
            for (const auto& u : m_units)
                if (u->id == m_block.units.front())
                    unitSays(time, *u, callsign(*u) + (passed ? radio::pick(m_radioSeed++, {", he's through the roadblock! Going after him.", ", he got past us!"})
                                                              : radio::pick(m_radioSeed++, {", he turned off before the roadblock. We're moving.",
                                                                                            ", he's not coming this way. Breaking down the block."})), passed);
            if (passed)
                say(out, "You got past the roadblock");
        }
        endRoadblock(time);
    }
}

// A unit at the roadblock. Returns once everyone has their orders.
void EmergencyServices::blockingUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PhysicsWorld& physics,
                                     const PlayerStatus& player, ServiceUnit& u, TrafficAgent& a, float time, float dt, ServiceEvents& out)
{
    using A = Pedestrian::Action;
    const glm::vec2 carAt = a.car ? xz(a.car->current.position) : glm::vec2(a.position.x, a.position.z);
    if (u.leavingBlock) {
        if (u.crewOut && !crewAboard(traffic, people, u, true))
            return;
        u.leavingBlock = false;
        u.blockSlot = -1;
        a.hold = false;
        a.orders.parkAcross = false;
        u.phase = ServiceUnit::Phase::Driving;
        u.phaseTime = 0.0f;
        traffic.setDestination(w, a, xz(m_wanted.lastKnown()));
        return;
    }
    const pursuit::Slot slot = pursuit::blockSlot(w, m_block.at, u.blockSlot);
    if (!a.hold) {
        if (!a.orders.parkAcross && (a.arrived || glm::length(carAt - slot.position) < 14.0f)) {
            a.orders.parkAcross = true;
            a.orders.parkAt = slot.position;
            a.orders.parkYaw = slot.yaw;
        }
        return;
    }
    if (!u.crewOut) {
        crewOut(w, traffic, people, u);
        return;
    }

    // Behind the cars, guns out; one of them by the kerb with the spikes.
    const glm::vec2 travel = m_block.at.travel, right = rightOf(travel);
    const float rw = w.roadWidth();
    const bool wholeRoad = m_block.units.size() > 1;
    // A lone car covers the suspect's own lanes, so the spikes come from the other side.
    const float side = wholeRoad ? 1.0f : -1.0f;
    const glm::vec2 line = m_block.at.centre - travel * (rw + 9.0f); // the near side of the junction
    const glm::vec2 kerb = line + right * (side * (rw * 0.5f + 0.9f));
    const glm::vec2 farEnd = kerb - right * (side * (wholeRoad ? rw + 0.4f : 10.0f));
    for (size_t i = 0; i < u.crew.size(); ++i) {
        Pedestrian* p = people.find(u.crew[i]);
        if (!p || p->hidden || p->state != Pedestrian::State::Responding)
            continue;
        Pedestrian::Orders& o = p->orders;
        m_crew[p->id].task = CrewState::Task::Standby;
        o.hasFace = true;
        o.face = {m_block.at.centre.x - travel.x * 60.0f, p->position.y + 1.4f, m_block.at.centre.y - travel.y * 60.0f};
        o.hasGoal = true;
        o.speed = 4.6f;
        o.arriveWithin = 0.5f;
        if (m_block.spikes && u.blockSlot == 0 && i == 0) {
            o.goal = kerb;
            const bool ready = glm::length(xz(p->position) - kerb) < 1.2f;
            o.action = m_block.strip && time - m_block.thrownAt < 0.8f ? A::Cuff : A::None; // (reaching forward: the throw)
            const float toLine = glm::dot(line - xz(player.feet), travel);
            const float v = glm::dot(xz(player.velocity), travel);
            const float across = std::abs(glm::dot(xz(player.feet) - line, right));
            if (!m_block.strip && ready && player.car && v > 3.0f && across < rw * 0.5f + 1.0f && toLine > 4.0f &&
                toLine < std::max(v * 1.6f, 16.0f)) {
                m_block.strip = throwSpikes(w, kerb, farEnd, time, u.id);
                m_block.thrownAt = time;
            }
            // Out of the road again before the cars behind come through.
            if (m_block.strip && (toLine < -7.0f || time - m_block.thrownAt > 7.0f))
                pullSpikes(m_block.strip, time);
            continue;
        }
        // Spread out behind the car: two officers, or a squad of soldiers.
        const float away = (float(i) - float(u.crew.size() - 1) * 0.5f) * (u.army ? 1.5f : 2.2f);
        o.goal = slot.position + travel * (u.army ? 3.3f : 2.9f) + right * away;
        o.action = m_wanted.stars() >= 3 ? (glm::length(xz(p->position) - o.goal) < 1.0f ? A::AimPistol : A::PistolLow) : A::None;
        if (u.army)
            blockFire(physics, player, u, *p, time, dt, out);
    }
}

// A soldier at a Guard roadblock: rifle bursts at the suspect coming up the road
// (or on foot near it) once they're in range and in sight.
void EmergencyServices::blockFire(const PhysicsWorld& physics, const PlayerStatus& player, ServiceUnit& u, Pedestrian& p, float time, float dt,
                                  ServiceEvents& out)
{
    CrewState& cs = m_crew[p.id];
    cs.task = Task::Shoot;
    cs.shootIn -= dt;
    const float dist = glm::length(xz(player.feet) - xz(p.position));
    // (Only once in place behind the truck: nobody fires on the run here.)
    if (cs.shootIn > 0.0f || dist > 110.0f || p.disarmed || player.down || !m_wanted.active() || m_wanted.stars() < WantedLevel::kArmyStars ||
        glm::length(xz(p.position) - p.orders.goal) > 1.5f)
        return;
    const glm::vec3 eye = p.position + glm::vec3(0.0f, 1.6f, 0.0f);
    if (const RayHit hit = physics.castRay(eye, player.chest); hit.hit && (1.0f - hit.fraction) * glm::length(player.chest - eye) > 1.2f) {
        cs.shootIn = 0.3f; // something in the way: look again shortly
        return;
    }
    Random rng(hashOf(p.id, uint64_t(time * 100.0f), 0xB10Cu));
    cs.shootIn = (++cs.burst % 3 != 0) ? rng.range(0.09f, 0.13f) : rng.range(0.6f, 1.3f);
    const glm::vec3 muzzle = p.bones[ForeArmR].position + p.bones[ForeArmR].rotation * glm::vec3(0.0f, -0.42f, 0.0f);
    out.rifleShots.push_back({muzzle, player.chest + glm::vec3(rng.range(-0.6f, 0.6f), rng.range(-0.4f, 0.5f), rng.range(-0.6f, 0.6f))});
    p.orders.lastShot = time;
    ++m_block.roundsFired;
    Disturbance g;
    g.kind = Disturbance::Kind::Gunshot;
    g.position = muzzle;
    g.radius = 80.0f;
    out.disturbances.push_back(g);
    if (time - m_lastShotsOnAir > 15.0f) {
        m_lastShotsOnAir = time;
        unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", engaging at the roadblock!", ", contact! Firing on the vehicle!"}), true);
    }
    const float speed = glm::length(xz(player.velocity));
    float hit = 0.5f - dist * 0.005f - speed * 0.035f;
    if (player.car)
        hit *= 0.35f;
    if (rng.chance(std::clamp(hit, 0.05f, 0.6f))) {
        const float dmg = rng.range(14.0f, 24.0f);
        const float z = rng.range(0.0f, 1.0f);
        out.playerDamage += dmg;
        out.playerHits.push_back({dmg, z < 0.07f ? 0 : z < 0.55f ? 1 : z < 0.77f ? 2 : 3, muzzle, p.id});
    }
}

bool EmergencyServices::stageRoadblock(const World& w, TrafficSystem& traffic, const PlayerStatus& player, int blocks, int cars, float time, bool army)
{
    const glm::vec2 fwd = player.car ? forwardOf(player.car->current.rotation) : glm::vec2(player.aimDirection.x, player.aimDirection.z);
    const pursuit::BlockPoint p = pursuit::blockPoint(w, xz(player.feet), fwd * 10.0f, blocks);
    if (!p.found || m_block.active)
        return false;
    m_block.active = true;
    m_block.staged = true;
    m_block.at = p;
    m_block.units.clear();
    m_block.spikes = !army;
    m_block.army = army;
    m_block.strip = 0;
    m_block.set = false;
    m_block.orderedAt = time;
    for (int i = 0; i < cars; ++i) {
        auto u = std::make_unique<ServiceUnit>();
        u->id = m_nextUnit++;
        u->scene = p.centre;
        u->home = u->spawnAt = p.centre + p.travel * 200.0f;
        u->homeName = army ? "Fort Ironclad" : "the 1st District";
        u->army = army;
        u->lights = !army;
        TrafficAgent* a = traffic.spawnService(w, modelOf(*u), u->id * 31u, p.centre, p.centre, u->id);
        if (!a)
            continue;
        u->agent = a->id;
        ServiceUnit& unit = *u;
        m_units.push_back(std::move(u));
        assignToBlock(w, traffic, unit);
        const pursuit::Slot s = pursuit::blockSlot(w, p, unit.blockSlot);
        a->orders.parkAcross = true;
        a->orders.parkAt = s.position;
        a->orders.parkYaw = s.yaw;
        a->position = a->previousPosition = {s.position.x, streets::roadHeight(w, s.position), s.position.y};
        a->yaw = a->previousYaw = s.yaw;
        a->speed = 0.0f;
        a->hold = true;
        a->lightsOn = !army;
    }
    return !m_block.units.empty();
}

// ---- Boxed in -------------------------------------------------------------------------------

// The suspect's car has stopped with officers round it: one goes to the
// driver's door and pulls them out, the rest cover. Returns true if this
// officer has their orders.
bool EmergencyServices::boxedIn(PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u, size_t member, float time, float dt,
                                ServiceEvents& out)
{
    using A = Pedestrian::Action;
    Pedestrian* p = people.find(u.crew[member]);
    if (!p || !player.car)
        return false;
    Pedestrian::Orders& o = p->orders;
    CrewState& cs = m_crew[p->id];
    const glm::vec3 carAt = player.car->current.position;
    const glm::quat rot = player.car->current.rotation;
    if (member == 0 && cs.task != Task::Chase && cs.task != Task::Arrest) { // (newly sent to the door)
        cs.doorFor = 0.0f;
        cs.slot = 0;
    }
    // The driver's door, or the passenger's if the driver's side can't be reached (the
    // car spun up against a wall, a parked car or a squad car).
    glm::vec3 doorAt = m_models[size_t(player.car->model)].driverDoor;
    if (cs.slot == 1)
        doorAt.x = -doorAt.x;
    const glm::vec3 door = carAt + rot * doorAt;
    o.hasFace = true;
    o.face = carAt + glm::vec3(0.0f, 1.0f, 0.0f);
    o.hasGoal = true;
    o.speed = 4.6f;
    if (time - m_boxedOnAir > 20.0f) {
        m_boxedOnAir = time;
        say(out, "Officer: \"Out of the car! Let me see your hands!\"");
        unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", he's boxed in. Moving up on the vehicle.", ", vehicle's stopped, we're on him."}), true);
    }
    if (member != 0) {
        // Covering from the front corner on the driver's side.
        cs.task = Task::Comply;
        o.goal = xz(carAt + rot * glm::vec3(3.2f, 0.0f, 3.6f));
        o.arriveWithin = 1.0f;
        o.action = A::AimPistol;
        return true;
    }
    o.goal = xz(door);
    o.arriveWithin = 0.5f;
    const float fromDoor = glm::length(xz(p->position) - xz(door));
    // Held up close to the car for a while (the door's against something, or the car's
    // in the way of the walk round): reaching in from a little further off will do.
    // (It grows from 8 s into each try, so an officer pressed a step short of the door gets
    // there a few seconds later instead of giving up on that side.)
    const float tried = std::fmod(cs.doorFor, 16.0f);
    const float reach = 1.3f + std::clamp((tried - 8.0f) * 0.15f, 0.0f, 1.2f);
    const bool atDoor = fromDoor < reach;
    if (atDoor) {
        cs.doorFor = 0.0f;
    } else if ((cs.doorFor += dt) > 0.0f && std::fmod(cs.doorFor, 16.0f) < std::fmod(cs.doorFor - dt, 16.0f)) {
        cs.slot = cs.slot == 1 ? 0 : 1; // try the other side
        redline::log::info(std::string("Police: can't get to the ") + (cs.slot == 1 ? "driver's" : "passenger's") + " door (" +
                           std::to_string(int(fromDoor * 10.0f) / 10.0f).substr(0, 4) + " m off), trying the other side");
    }
    cs.task = atDoor ? Task::Arrest : Task::Chase;
    o.action = atDoor ? A::Cuff : A::PistolLow;
    if (atDoor && arrests && m_doorStep != time) {
        m_doorStep = time; // one officer's worth of pulling, however many are at the door
        m_doorTimer += dt;
        if (m_doorTimer > 2.8f) {
            m_doorTimer = 0.0f;
            out.busted = true;
            say(out, "Busted! Pulled out of the car and taken to " + u.homeName);
            unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", driver's out of the vehicle, one in custody. Code four.",
                                                                       ", suspect in custody. Code four."}));
            dispatchSays(time + 0.3f, "Copy, " + callsign(u) + ", code four. All units, code four, suspect in custody.");
            standDown();
        }
    }
    return true;
}

} // namespace sandbox
