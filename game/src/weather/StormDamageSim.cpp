// Storm damage in the running game (Simulation's side of weather/StormDamage):
// what fell gets a collider to drive into, a road it blocks is driven round,
// the streets a downed line fed go dark, live wires on the ground bite.

#include "Simulation.h"

#include "Cars.h"
#include "Pedestrians.h"
#include "Player.h"
#include "ShockingEvents.h"
#include "body/Body.h"
#include "weather/StormDamage.h"
#include "weather/Hail.h"
#include "destruction/GlassSystem.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {

// The trunk (or pole) lying as it fell: a box from its foot along it.
// Trees: only the trunk up into the crown is solid (the crown gives).
void fallenBox(const weather::Downed& d, glm::vec3& centre, glm::vec3& half, glm::quat& rot)
{
    const float len = std::max(d.height - d.pivot, 1.0f) * (d.kind == weather::DownKind::Pole ? 1.0f : 0.62f);
    const glm::vec3 axis(d.dir.x * std::sin(d.angle), std::cos(d.angle), d.dir.y * std::sin(d.angle));
    centre = d.foot() + axis * (len * 0.5f);
    const float r = std::max(d.radius, 0.12f);
    half = glm::vec3(r, r, len * 0.5f);
    // +Z of the box along the trunk.
    const glm::vec3 z = glm::normalize(axis);
    glm::vec3 x = glm::cross(glm::vec3(0, 1, 0), z);
    if (glm::length(x) < 1e-3f)
        x = {1, 0, 0};
    x = glm::normalize(x);
    const glm::vec3 y = glm::cross(z, x);
    rot = glm::quat_cast(glm::mat3(x, y, z));
}

} // namespace

void Simulation::stepStormDamage()
{
    if (!m_storm)
        return;
    m_storm->enabled = stormDamageEnabled;
    m_storm->clockHours = m_body->clock();
    const glm::vec3 focus = m_playerCar ? m_playerCar->current.position : m_player->feet();
    m_storm->step(kStep, *m_weather, focus, focus);

    // Where a falling thing stops: a house, a wall, a car in the way (once
    // the chunk has dropped the standing tree from its collision).
    m_storm->checkRests([this](const weather::Downed& d) -> float {
        const glm::vec3 foot = d.foot();
        if (m_collision->rebuilding(m_collision->chunkOf(foot)) || d.since < 0.6f)
            return std::nanf(""); // not yet
        const float len = std::max(d.height - d.pivot, 1.0f) * 0.9f;
        for (float a = 0.3f; a < std::min(d.rest, 1.3f); a += 0.07f) {
            const glm::vec3 axis(d.dir.x * std::sin(a), std::cos(a), d.dir.y * std::sin(a));
            const redline::physics::RayHit hit = m_physics->castRay(foot + axis * 2.5f, foot + axis * len, false);
            if (hit.hit)
                return a - 0.04f;
        }
        return d.rest;
    });

    // Chunks to build again (the standing copy gone, or a new pole up), a
    // few at once: wild trees coming down in a storm come in bursts.
    for (const auto& r : m_storm->takeRebuilds())
        m_stormRebuilds.push_back(r);
    m_stormRebuildIn -= kStep;
    if (!m_stormRebuilds.empty() && m_stormRebuildIn <= 0.0f) {
        for (const auto& [lo, hi] : m_stormRebuilds)
            rebuildChunksAround(lo, hi);
        m_stormRebuilds.clear();
        m_stormRebuildIn = 0.4f;
    }

    // Colliders for what's lying there (and none for what's been cleared).
    JPH::BodyInterface& bi = m_physics->bodies();
    std::unordered_set<uint32_t> present;
    for (const weather::Downed& d : m_storm->downed()) {
        if (!d.landed)
            continue;
        present.insert(d.id);
        if (m_stormBodies.count(d.id))
            continue;
        glm::vec3 centre, half;
        glm::quat rot;
        fallenBox(d, centre, half, rot);
        JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.02f);
        m_stormBodies[d.id] = m_physics->addStatic(box.GetPtr(), centre, rot);
    }
    for (auto it = m_stormBodies.begin(); it != m_stormBodies.end();) {
        if (!present.count(it->first)) {
            m_physics->removeAndDestroy(it->second);
            it = m_stormBodies.erase(it);
        } else {
            ++it;
        }
    }
    (void)bi;

    // The streets with no power.
    if (m_storm->outageVersion() != m_stormOutages) {
        m_stormOutages = m_storm->outageVersion();
        m_grid->setLineOutages(m_storm->outages());
    }

    // Live wires on the ground: walk into one and it bites (once a second
    // while you're in it, hard enough to put you down in a few).
    m_stormShock = std::max(m_stormShock - kStep, 0.0f);
    if (!m_playerCar && m_player->state() == Player::State::OnFoot) {
        const glm::vec3 me = m_player->feet();
        for (const weather::DownedSpan& sp : m_storm->spans()) {
            if (!sp.live)
                continue;
            if (glm::length(glm::vec2(me.x - sp.ground.x, me.z - sp.ground.z)) < 1.6f && std::abs(me.y - sp.ground.y) < 1.5f &&
                m_stormShock <= 0.0f) {
                changeHealth(-34.0f);
                m_stormShock = 1.0f;
                m_stormEvents.push_back({weather::StormEvent::Kind::Arc, sp.ground + glm::vec3(0, 0.2f, 0), 1.5f, 0});
            }
        }
    }

    for (const weather::StormEvent& e : m_storm->takeEvents())
        m_stormEvents.push_back(e);
    if (m_stormEvents.size() > 256)
        m_stormEvents.erase(m_stormEvents.begin(), m_stormEvents.end() - 256);
    stepTornadoes();
    stepLightning();
    stepHail();
}

void Simulation::stepTornadoes()
{
    const weather::TornadoSystem& tor = m_storm->tornadoes();
    for (const weather::TornadoEvent& e : m_storm->takeTornadoEvents())
        m_tornadoEvents.push_back(e);
    if (m_tornadoEvents.size() > 128)
        m_tornadoEvents.erase(m_tornadoEvents.begin(), m_tornadoEvents.end() - 128);
    if (tor.tornadoes().empty())
        return;
    JPH::BodyInterface& bi = m_physics->bodies();
    const float rho = 1.2f; // kg/m3
    auto windAt = [&](const glm::vec3& p) { return m_storm->tornadoes().windAt(glm::vec2(p.x, p.z)); };
    auto liftAt = [&](const glm::vec3& p) {
        float w = 0.0f;
        for (const weather::Tornado& t : tor.tornadoes())
            w += t.liftAt(glm::vec2(p.x, p.z));
        return w;
    };
    auto near = [&](const glm::vec3& p) {
        for (const weather::Tornado& t : tor.tornadoes())
            if (glm::length(glm::vec2(p.x, p.z) - t.pos) < t.damageRadius * 3.0f + 30.0f)
                return true;
        return false;
    };

    // Cars: drag across their side, lift over the roof and the updraft under the floor. A car
    // shrugs off an EF0, slides in an EF2's core, and an EF3's lifts and rolls it (as surveys find).
    for (const auto& car : m_cars->cars()) {
        if (!car->vehicle || !near(car->current.position))
            continue;
        const JPH::BodyID body = car->vehicle->body();
        const glm::vec3 v = toGlm(bi.GetLinearVelocity(body));
        const glm::vec2 w = windAt(car->current.position);
        const glm::vec2 rel = w - glm::vec2(v.x, v.z);
        const float speed = glm::length(rel);
        if (speed < 15.0f)
            continue;
        const float side = 6.5f, top = 8.0f;
        const glm::vec2 drag = rel * (0.5f * rho * 1.0f * side * speed);
        const float up = 0.5f * rho * 0.35f * top * speed * speed + 0.5f * rho * 1.0f * top * liftAt(car->current.position) *
                                                                         liftAt(car->current.position);
        // Pushed a little above its middle: it rocks onto two wheels before it goes.
        bi.AddForce(body, JPH::Vec3(drag.x, up, drag.y), toJolt(car->current.position + glm::vec3(0.0f, 0.5f, 0.0f)));
    }
    // Loose props (bins, signs, cones) fly.
    for (const Prop& p : m_props) {
        const glm::vec3 pos = toGlm(bi.GetPosition(p.body));
        if (!near(pos))
            continue;
        const glm::vec2 rel = windAt(pos) - glm::vec2(toGlm(bi.GetLinearVelocity(p.body)).x, toGlm(bi.GetLinearVelocity(p.body)).z);
        const float speed = glm::length(rel);
        if (speed < 12.0f)
            continue;
        const float area = 0.6f;
        const float lift = liftAt(pos);
        bi.AddForce(p.body, JPH::Vec3(rel.x * 0.5f * rho * area * speed, 0.5f * rho * area * lift * lift, rel.y * 0.5f * rho * area * speed));
    }
    // People out in it are knocked flat (EF1 and up), and the debris in the air hurts.
    for (auto& pp : m_peds->people()) {
        Pedestrian& p = *pp;
        if (p.hidden || p.state == Pedestrian::State::Ragdoll || p.state == Pedestrian::State::Down || !near(p.position))
            continue;
        const glm::vec2 w = windAt(p.position);
        const float speed = glm::length(w);
        auto it = m_tornadoKnocked.find(p.id);
        if (speed < 36.0f || (it != m_tornadoKnocked.end() && m_time - it->second < 5.0f))
            continue;
        m_tornadoKnocked[p.id] = m_time;
        const float lift = liftAt(p.position);
        m_peds->injure(p, glm::vec3(w.x, std::min(lift * 0.5f, 12.0f), w.y) * 0.35f, std::clamp((speed - 36.0f) / 40.0f, 0.15f, 1.0f));
    }
    if (m_tornadoKnocked.size() > 512)
        m_tornadoKnocked.clear();
    // The player: on foot, it staggers then floors him; debris cuts him up. In a car, it's the car's problem.
    m_tornadoHurt = std::max(m_tornadoHurt - kStep, 0.0f);
    if (!m_playerCar && m_player->state() == Player::State::OnFoot) {
        const glm::vec3 me = m_player->feet();
        const glm::vec2 w = windAt(me);
        const float speed = glm::length(w);
        if (speed > 40.0f && m_tornadoHurt <= 0.0f) {
            const float lift = liftAt(me);
            m_player->knockDown(glm::vec3(w.x, std::min(2.0f + lift * 0.4f, 14.0f), w.y) * 0.4f);
            m_tornadoHurt = 3.0f;
        } else if (speed > 30.0f && m_tornadoHurt <= 0.0f) {
            motion::Hit hit;
            hit.kind = motion::Hit::Kind::Blast;
            hit.bone = Chest;
            hit.impulse = glm::vec3(w.x, 0.0f, w.y) * 2.0f;
            m_player->stagger(hit);
            m_tornadoHurt = 1.5f;
        }
    }
    if (!godMode && m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f) {
        const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
        const float speed = glm::length(windAt(me));
        // Debris: wood, glass, gravel at highway speeds (in a car the glass goes first).
        if (speed > 38.0f)
            changeHealth(-(speed - 38.0f) * (m_playerCar ? 0.08f : 0.25f) * kStep);
    }
    // Houses and street furniture along the track (destruction/): a few times a second.
    m_tornadoBuildIn -= kStep;
    if (m_tornadoBuildIn <= 0.0f) {
        m_tornadoBuildIn = 0.5f; // (each house takes a hit at most every 2 s anyway)
        const glm::vec3 eye = m_playerCar ? m_playerCar->current.position : m_player->feet();
        for (const weather::Tornado& t : tor.tornadoes()) {
            const float s = t.strength();
            if (s < 0.1f || glm::length(glm::vec2(eye.x, eye.z) - t.pos) > 2500.0f)
                continue;
            const glm::vec3 c(t.pos.x, m_world->groundHeight(t.pos), t.pos.y);
            m_destruction->windDamage(c, t.damageRadius, t.vmax * s, glm::vec3(t.vel.x, 0.0f, t.vel.y));
            if (t.vmax * s > 35.0f)
                m_propKnocks->knockNear(c, t.damageRadius, glm::vec3(t.vel.x * 1.5f, 10.0f, t.vel.y * 1.5f));
        }
    }
    // People round about see it coming (or hear it: the roar carries).
    m_tornadoShockIn -= kStep;
    if (m_tornadoShockIn <= 0.0f) {
        m_tornadoShockIn = 1.0f;
        const glm::vec3 me = m_player->feet();
        for (const weather::Tornado& t : tor.tornadoes()) {
            if (glm::length(glm::vec2(me.x, me.z) - t.pos) > 1500.0f)
                continue;
            m_peds->shock(Shock::Tornado, glm::vec3(t.pos.x, me.y, t.pos.y), 0x7A000000u | t.id);
        }
    }
}

void Simulation::stormObstacles(std::vector<TrafficObstacle>& out) const
{
    if (!m_storm)
        return;
    for (const weather::Downed& d : m_storm->downed()) {
        if (!d.landed || !d.onRoad)
            continue;
        const glm::vec3 a = d.foot(), b = d.top();
        TrafficObstacle o;
        o.position = {(a.x + b.x) * 0.5f, (a.z + b.z) * 0.5f};
        o.forward = d.dir;
        o.halfLength = 0.5f * glm::length(glm::vec2(b.x - a.x, b.z - a.z)) + 0.5f;
        o.halfWidth = d.kind == weather::DownKind::Pole ? 0.6f : std::max(1.5f, d.height * 0.22f);
        o.stalled = true;
        out.push_back(o);
    }
    // Floods (SD4): drivers stop short of water deeper than about a hubcap
    // ("turn around, don't drown"), nearest first, a block of 8 m at a time.
    if (m_floods && m_floods->active()) {
        const weather::FloodField& F = *m_floods;
        const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
        std::vector<std::pair<float, glm::vec2>> deep;
        for (int z = 1; z < weather::FloodField::kN; z += 4)
            for (int x = 1; x < weather::FloodField::kN; x += 4) {
                const weather::FloodBed k = F.kind(x, z);
                if (k != weather::FloodBed::Street && k != weather::FloodBed::Trench)
                    continue;
                float d = 0.0f;
                for (int j = 0; j < 4; ++j)
                    d = std::max(d, F.depth(x + (j & 1) * 2 - 1, z + (j >> 1) * 2 - 1 + 1));
                if (d < 0.28f)
                    continue;
                const glm::vec2 c = F.origin() + glm::vec2(float(x) + 1.0f, float(z) + 1.0f) * weather::FloodField::kCell;
                deep.push_back({glm::length(c - glm::vec2(me.x, me.z)), c});
            }
        std::sort(deep.begin(), deep.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < deep.size() && i < 64; ++i) {
            TrafficObstacle o;
            o.position = deep[i].second;
            o.halfLength = o.halfWidth = 4.2f;
            o.stalled = true;
            out.push_back(o);
        }
    }
}

// Lightning (SD3): people and cars as targets; what a strike does to them,
// and to the roof it set alight.
void Simulation::stepLightning()
{
    if (!m_storm->extraTargets) {
        m_storm->extraTargets = [this](glm::vec3 p, float radius, std::vector<weather::StrikeTarget>& out) {
            const auto within = [&](const glm::vec3& q) { return glm::length(glm::vec2(q.x - p.x, q.z - p.z)) <= radius; };
            for (const auto& car : m_cars->cars()) {
                if (!car || !within(car->current.position))
                    continue;
                weather::StrikeTarget t;
                t.kind = weather::StrikeKind::Car;
                t.top = car->current.position + glm::vec3(0.0f, 0.8f, 0.0f);
                t.height = 1.5f;
                t.key = car->id;
                out.push_back(t);
            }
            for (const auto& pp : m_peds->people()) {
                const Pedestrian& q = *pp;
                if (q.hidden || q.state == Pedestrian::State::Ragdoll || q.state == Pedestrian::State::Down || !within(q.position))
                    continue;
                weather::StrikeTarget t;
                t.kind = weather::StrikeKind::Person;
                t.top = q.position + glm::vec3(0.0f, 1.75f, 0.0f);
                t.height = 1.75f;
                t.key = q.id;
                out.push_back(t);
            }
            if (!m_playerCar && m_player->state() == Player::State::OnFoot && within(m_player->feet())) {
                weather::StrikeTarget t;
                t.kind = weather::StrikeKind::Person;
                t.top = m_player->feet() + glm::vec3(0.0f, 1.8f, 0.0f);
                t.height = 1.8f;
                t.key = kPlayerStrikeKey;
                out.push_back(t);
            }
        };
    }
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    for (const weather::Strike& s : m_storm->takeNewStrikes()) {
        if (!s.near)
            continue;
        switch (s.kind) {
        case weather::StrikeKind::Building:
            // Wiring arcing in the attic: a fire that takes a while to show.
            if (s.fire)
                m_destruction->igniteNear(s.at - glm::vec3(0.0f, 1.0f, 0.0f), 25.0f, false);
            break;
        case weather::StrikeKind::Person:
            if (s.key == kPlayerStrikeKey) {
                // Most people struck live: thrown down, burnt, ears ringing, heart in a twist.
                m_player->knockDown(glm::vec3(0.0f, 2.5f, 0.0f));
                if (!godMode)
                    changeHealth(-(55.0f + 30.0f * std::clamp((s.peakKA - 20.0f) / 60.0f, 0.0f, 1.0f)));
            } else if (Pedestrian* q = m_peds->find(uint32_t(s.key))) {
                m_peds->injure(*q, glm::vec3(0.0f, 3.0f, 0.0f), s.peakKA > 60.0f ? 1.0f : 0.7f);
            }
            break;
        default:
            break;
        }
        // Close by, it's a flash and a deafening crack at once: everybody jumps.
        if (glm::length(glm::vec2(s.at.x - me.x, s.at.z - me.z)) < 600.0f)
            m_peds->shock(Shock::Lightning, s.ground, 0x7B000000u | s.id);
        // Side flash and step potential: people standing within a few metres go down too.
        for (auto& pp : m_peds->people()) {
            Pedestrian& q = *pp;
            if (q.hidden || q.state == Pedestrian::State::Ragdoll || q.state == Pedestrian::State::Down)
                continue;
            if (s.kind == weather::StrikeKind::Person && q.id == uint32_t(s.key))
                continue;
            const float d = glm::length(glm::vec2(q.position.x - s.ground.x, q.position.z - s.ground.z));
            if (d < 3.0f + 0.04f * s.peakKA)
                m_peds->injure(q, glm::normalize(glm::vec3(q.position.x - s.ground.x + 0.01f, 1.0f, q.position.z - s.ground.z)) * 2.0f, 0.4f);
        }
        if (!m_playerCar && m_player->state() == Player::State::OnFoot && s.key != kPlayerStrikeKey) {
            const float d = glm::length(glm::vec2(m_player->feet().x - s.ground.x, m_player->feet().z - s.ground.z));
            if (d < 3.0f + 0.04f * s.peakKA) {
                m_player->knockDown(glm::vec3(m_player->feet().x - s.ground.x, 1.5f, m_player->feet().z - s.ground.z) * 0.3f);
                if (!godMode)
                    changeHealth(-15.0f);
            }
        }
    }
}

// Hail (SD3): stones denting the cars out in it (a few times a second on a car in golf
// balls), breaking windscreens, hurting people caught in the open.
void Simulation::stepHail()
{
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const float hereHail = m_weather->at(me).hail;
    m_hailShockIn -= kStep;
    if (hereHail < 5.0f && m_hailAcc.empty())
        return;
    // People run for cover from anything bigger than marbles.
    if (hereHail >= 15.0f && m_hailShockIn <= 0.0f) {
        m_hailShockIn = 2.0f;
        m_peds->shock(Shock::Hail, me, 0x7C000000u | uint32_t(m_time));
    }
    uint32_t& rng = m_hailRng;
    const auto unit = [&] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) * (1.0f / 16777216.0f);
    };
    // The cars: only round the player (the rest are out of sight).
    for (const auto& carPtr : m_cars->cars()) {
        if (!carPtr)
            continue;
        Car& car = *carPtr;
        if (glm::length(car.current.position - me) > 180.0f)
            continue;
        const float maxD = m_weather->at(car.current.position).hail;
        if (maxD < 15.0f)
            continue;
        if (car.model < 0 || size_t(car.model) >= m_carModels.size())
            continue;
        if (m_carTops.size() < m_carModels.size())
            m_carTops.resize(m_carModels.size());
        weather::CarTop& top = m_carTops[size_t(car.model)];
        if (!top.valid())
            top = weather::carTopOf(m_carModels[size_t(car.model)].body);
        if (!top.valid())
            continue;
        const float area = (top.max.x - top.min.x) * (top.max.y - top.min.y) * 0.8f;
        float& acc = m_hailAcc[car.id];
        acc += weather::hailFallPerM2s(maxD) * area * kStep;
        bool changed = false;
        while (acc >= 1.0f) {
            acc -= 1.0f;
            const float d = weather::hailStoneSize(maxD, unit());
            const float e = weather::hailEnergy(d);
            glm::vec3 p;
            bool glass = false;
            if (!weather::carTopPoint(top, unit(), unit(), p, glass))
                continue;
            Dent dent;
            dent.point = p;
            dent.direction = glm::vec3(0.0f, -1.0f, 0.0f);
            dent.radius = std::max(0.02f, d * 0.0009f);
            dent.depth = weather::hailDentDepth(e);
            if (glass) {
                dent.depth = 0.0f;
                if (unit() < weather::hailGlassBreak(e))
                    dent.shatter = 0.05f + d * 0.002f; // a star crack round the hit (laminated: it holds)
            }
            if ((dent.depth <= 0.0f && dent.shatter <= 0.0f) || car.dents.size() >= 36) // (leave room for bullets and crashes)
                continue;
            car.dents.push_back(dent);
            car.damage = std::min(1.0f, car.damage + dent.depth * 0.5f);
            changed = true;
        }
        // The body mesh is rebuilt from the dents: once a second is plenty.
        if (changed)
            m_hailDirty.insert(car.id);
    }
    if (m_hailAcc.size() > 256)
        m_hailAcc.clear();
    m_hailFlush -= kStep;
    if (m_hailFlush <= 0.0f) {
        m_hailFlush = 1.0f;
        if (!m_hailDirty.empty())
            for (const auto& c : m_cars->cars())
                if (c && m_hailDirty.count(c->id))
                    ++c->damageVersion;
        m_hailDirty.clear();
    }
    // Big hail breaks windows (destruction/GlassSystem): a few tries a second round the player.
    if (hereHail >= 45.0f) {
        m_hailGlassIn -= kStep;
        if (m_hailGlassIn <= 0.0f) {
            m_hailGlassIn = 0.5f;
            for (int i = 0; i < 3; ++i) {
                const glm::vec2 off((unit() - 0.5f) * 80.0f, (unit() - 0.5f) * 80.0f);
                const glm::vec2 at(me.x + off.x, me.z + off.y);
                const glm::vec3 p(at.x, m_world->groundHeight(at) + 2.0f + 10.0f * unit(), at.y);
                if (unit() < weather::hailGlassBreak(weather::hailEnergy(hereHail)))
                    m_destruction->glass().strike(p, 1.2f, p + glm::vec3(0.0f, 8.0f, 0.0f));
            }
        }
    }
    // The player out in it: every stone to the head and shoulders hurts; golf balls knock you about.
    if (!m_playerCar && m_player->state() == Player::State::OnFoot && hereHail >= 15.0f) {
        const glm::vec3 head = m_player->feet() + glm::vec3(0.0f, 1.9f, 0.0f);
        const bool covered = m_physics->castRay(head, head + glm::vec3(0.0f, 30.0f, 0.0f), false).hit;
        if (!covered) {
            m_hailOnMe += weather::hailFallPerM2s(hereHail) * 0.15f * kStep;
            while (m_hailOnMe >= 1.0f) {
                m_hailOnMe -= 1.0f;
                const float e = weather::hailEnergy(weather::hailStoneSize(hereHail, unit()));
                if (!godMode && e > 0.3f)
                    changeHealth(-std::min(e * 2.5f, 30.0f));
                if (e > 6.0f) {
                    motion::Hit hit;
                    hit.kind = motion::Hit::Kind::Blast;
                    hit.bone = Head;
                    hit.impulse = glm::vec3(0.0f, -e * 0.3f, 0.0f);
                    m_player->stagger(hit);
                }
            }
        }
    }
}

} // namespace sandbox
