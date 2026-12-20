// Trees T13: footprints, tyre ruts, hoof and paw prints and the shape of a
// body in mud and sand. The snow's tracks (weather/SnowTracks, the winter
// thread's) do the same in snow; these use two more SnowTracks, one for mud
// and one for sand, with their own atlases (Surfaces::mudTracks/sandTracks).
//
// Mud prints last: only heavy rain softens them away (over hours), or a
// couple of days of weather. Loose dry sand slumps into a print in the wind;
// prints in the swash are washed out within a minute.

#include "Simulation.h"
#include "GroundMeshes.h"
#include "wildlife/Species.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

constexpr float kPiG = 3.14159265f;

// Which tracks (0 none, 1 mud, 2 sand) and how they print.
int softKind(const SoftGround& g, weather::TrackGround& tg)
{
    tg = {};
    if (g.mud < 0.35f && g.sand < 0.35f)
        return 0;
    tg.snow = true; // "something to print in"
    tg.depth = g.depth;
    tg.fresh = 1.0f; // no snow-grey tint
    return g.sand >= g.mud ? 2 : 1;
}

} // namespace

void Simulation::stepGroundTracks()
{
    if (!m_weather)
        return;
    const glm::vec3 me = m_player->feet();
    const float now = m_time;
    const weather::WeatherSystem& wx = *m_weather;
    auto softAt = [&](const glm::vec3& p, weather::TrackGround& tg) {
        if (groundKindAt({p.x, p.z}) != 2)
            return 0;
        const weather::GroundWater& gw = wx.groundAt(p);
        if (gw.snowDepth > 0.004f)
            return 0; // snow over it: the snow's tracks have it
        return softKind(softGroundAt(*m_world, {p.x, p.z}, gw.wet), tg);
    };
    auto tracksFor = [&](int k) -> weather::SnowTracks& { return k == 2 ? m_sandTracks : m_mudTracks; };

    // What presses the plants down (trample), off the roads: live this step, with trails that spring back.
    m_trample.step(kStep);
    auto offRoad = [&](const glm::vec3& p) { return groundKindAt({p.x, p.z}) != 0; };
    if (m_player->state() == Player::State::OnFoot && m_player->locomotion().grounded && offRoad(me))
        m_trample.touch(1, me, 0.32f, trees::PushKind::Foot);
    if (m_player->state() == Player::State::Ragdoll && offRoad(me))
        m_trample.touch(2, me + glm::vec3(0.0f, 0.0f, 0.0f), 0.75f, trees::PushKind::Body);
    for (const auto& p : m_peds->people()) {
        if (p->hidden || p->riding || glm::length(p->position - me) > 70.0f || !offRoad(p->position))
            continue;
        const bool down = p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Ragdoll;
        m_trample.touch(0x100000u + p->id, p->position, down ? 0.75f : 0.3f, down ? trees::PushKind::Body : trees::PushKind::Foot);
    }
    for (const auto& a : m_wildlife->animals()) {
        if (glm::length(a->position - me) > 70.0f)
            continue;
        const wildlife::SpeciesInfo& info = wildlife::species(a->species);
        const bool dead = a->state == wildlife::AnimalState::Dead;
        m_trample.touch(0x400000u + a->id, a->position, std::clamp(info.bodyLength * (dead ? 0.5f : 0.3f), 0.12f, 1.4f),
                        dead ? trees::PushKind::Body : trees::PushKind::Paw);
    }
    for (const auto& c : m_cars->cars()) {
        if (!c->vehicle || glm::length(c->vehicle->state().position - me) > 90.0f)
            continue;
        for (int w = 0; w < 4; ++w) {
            const redline::physics::WheelState& ws = c->wheels[size_t(w)];
            if (ws.onGround && !ws.detached && offRoad(ws.contactPoint))
                m_trample.touch(0x10000000u + c->id * 4u + uint32_t(w), ws.contactPoint, std::max(0.35f, c->vehicle->settings().wheelWidth * 1.6f),
                                trees::PushKind::Tyre);
        }
    }

    // Tyres: ruts behind every wheel near the player, off the roads.
    for (const auto& c : m_cars->cars()) {
        if (!c->vehicle)
            continue;
        const bool near = glm::length(c->vehicle->state().position - me) < 160.0f;
        for (int w = 0; w < 4; ++w) {
            const uint32_t key = c->id * 4u + uint32_t(w);
            const redline::physics::WheelState& ws = c->wheels[size_t(w)];
            if (!near || !ws.onGround || ws.detached) {
                if (m_softTyreOn.erase(key)) {
                    m_mudTracks.tyreLifted(key);
                    m_sandTracks.tyreLifted(key);
                }
                continue;
            }
            // Look at the ground again only every half metre (most wheels are on roads).
            int& on = m_softTyreOn[key];
            auto [it, fresh] = m_softTyreAt.try_emplace(key, ws.contactPoint);
            if (fresh || glm::length(ws.contactPoint - it->second) > 0.5f) {
                it->second = ws.contactPoint;
                weather::TrackGround look;
                const int k = softAt(ws.contactPoint, look);
                if (k != on) {
                    m_mudTracks.tyreLifted(key);
                    m_sandTracks.tyreLifted(key);
                    on = k;
                }
            }
            if (on == 0)
                continue;
            weather::TrackGround tg;
            tg.snow = true;
            tg.fresh = 1.0f;
            tg.depth = on == 2 ? 0.05f : 0.08f; // a loaded tyre sinks in further than a foot
            const glm::vec3 n = groundNormalAt({ws.contactPoint.x, ws.contactPoint.z});
            const glm::vec3 fwd = ws.steering * glm::vec3(0, 0, 1);
            const float width = c->vehicle->settings().wheelWidth * (ws.tyre.condition == redline::physics::TyreCondition::Rim ? 0.5f : 1.0f);
            tracksFor(on).tyre(key, ws.contactPoint, n, fwd, width, tg, now);
        }
    }

    // Footfalls (as the snow's: one each half stride).
    auto walker = [&](uint32_t id, const LocomotionState& loco, const glm::vec3& feet, float yaw, float scale) {
        auto [it, fresh] = m_softPhase.try_emplace(id, loco.phase);
        const float before = it->second;
        it->second = loco.phase;
        if (fresh || !loco.grounded || loco.speed < 0.3f)
            return;
        const int a = int(std::floor(before / kPiG)), b = int(std::floor(loco.phase / kPiG));
        if (a == b)
            return;
        weather::TrackGround tg;
        const int k = softAt(feet, tg);
        if (k == 0)
            return;
        const bool left = (b & 1) == 0;
        const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), side(fwd.z, 0.0f, -fwd.x);
        const float spread = loco.speed > 2.8f ? 0.05f : 0.1f;
        const glm::vec3 at = feet + side * (left ? spread : -spread) + fwd * 0.05f;
        const float splay = (left ? 1.0f : -1.0f) * 0.12f;
        // Running in loose sand: the toe digs in and kicks a spray back (a scuff, not a print).
        const bool kick = k == 2 && loco.speed > 3.2f && (b % 3) == 0;
        tracksFor(k).foot({at.x, feet.y, at.z}, groundNormalAt({at.x, at.z}), yaw + splay,
                          kick ? weather::TrackKind::Scuff : left ? weather::TrackKind::BootLeft : weather::TrackKind::BootRight, scale, tg, now, id);
    };
    if (m_player->state() == Player::State::OnFoot)
        walker(0, m_player->locomotion(), m_player->feet(), m_player->yaw(), 1.05f);
    if (m_player->state() == Player::State::Ragdoll) {
        weather::TrackGround tg;
        if (!m_softPlayerPrinted && m_player->locomotion().speed < 0.5f) {
            const glm::vec3 p = m_player->feet();
            if (const int k = softAt(p, tg)) {
                tracksFor(k).foot(p, groundNormalAt({p.x, p.z}), m_player->yaw(), weather::TrackKind::Body, 1.0f, tg, now, 0);
                m_softPlayerPrinted = true;
            }
        }
    } else {
        m_softPlayerPrinted = false;
    }
    for (const auto& p : m_peds->people()) {
        if (glm::length(p->position - me) > 90.0f || p->hidden || p->riding)
            continue;
        const uint32_t id = 0x100000u + p->id;
        if (p->state == Pedestrian::State::Down) {
            if (m_softBodies.insert(id).second) {
                weather::TrackGround tg;
                if (const int k = softAt(p->position, tg))
                    tracksFor(k).foot(p->position, groundNormalAt({p->position.x, p->position.z}), p->yaw, weather::TrackKind::Body, 1.0f, tg, now, id);
            }
            continue;
        }
        if (p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Carried)
            continue;
        walker(id, p->loco, p->position, p->yaw, 1.0f);
    }

    // Animals: a print each stride (see stepSnowTracks).
    for (const auto& a : m_wildlife->animals()) {
        if (glm::length(a->position - me) > 120.0f || a->state == wildlife::AnimalState::Dead)
            continue;
        const uint32_t id = 0x400000u + a->id;
        auto [lit, first] = m_softLast.try_emplace(id, a->position);
        const glm::vec3 moved = a->position - lit->second;
        lit->second = a->position;
        if (first)
            continue;
        const wildlife::SpeciesInfo& info = wildlife::species(a->species);
        const float step = std::max(0.25f, info.bodyLength * 0.6f);
        float& acc = m_softStride[id];
        acc += glm::length(glm::vec2(moved.x, moved.z));
        if (acc < step)
            continue;
        acc = std::fmod(acc, step);
        weather::TrackGround tg;
        const int k = softAt(a->position, tg);
        if (k == 0)
            continue;
        weather::TrackKind kind = weather::TrackKind::Paw;
        float scale = std::clamp(info.shoulderHeight / 0.6f, 0.35f, 2.6f);
        switch (info.feet) {
        case wildlife::Feet::Hoof: kind = weather::TrackKind::Hoof; scale = std::clamp(info.shoulderHeight / 0.95f, 0.5f, 2.2f); break;
        case wildlife::Feet::Paw: kind = weather::TrackKind::Paw; break;
        case wildlife::Feet::Pad: kind = weather::TrackKind::CatPaw; break;
        case wildlife::Feet::Claw: kind = weather::TrackKind::Paw; scale *= 1.2f; break;
        }
        const glm::vec3 fwd(std::sin(a->yaw), 0.0f, std::cos(a->yaw)), side(fwd.z, 0.0f, -fwd.x);
        const float spread = a->speed > 2.5f ? 0.0f : info.shoulderHeight * 0.12f;
        const glm::vec3 n = groundNormalAt({a->position.x, a->position.z});
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            if (spread == 0.0f && s2 > 0)
                break;
            const glm::vec3 at = a->position + side * (float(s2) * spread);
            tracksFor(k).foot({at.x, a->position.y, at.z}, n, a->yaw, kind, scale, tg, now, id);
        }
    }
    // Shore birds and crows walking the beach or a muddy bank: little arrows.
    for (const wildlife::Bird& b : m_wildlife->birds()) {
        if (!b.landed || b.dead || b.walkSpeed < 0.05f || glm::length(b.position - me) > 60.0f)
            continue;
        const uint32_t id = 0x800000u + b.id;
        auto [lit, first] = m_softLast.try_emplace(id, b.position);
        const glm::vec3 moved = b.position - lit->second;
        lit->second = b.position;
        if (first)
            continue;
        float& acc = m_softStride[id];
        acc += glm::length(glm::vec2(moved.x, moved.z));
        if (acc < 0.09f)
            continue;
        acc = 0.0f;
        weather::TrackGround tg;
        const int k = softAt(b.position, tg);
        if (k == 0)
            continue;
        const glm::vec3 fwd(std::sin(b.yaw), 0.0f, std::cos(b.yaw)), side(fwd.z, 0.0f, -fwd.x);
        const float hop = (m_softStride.size() & 1) ? 0.025f : -0.025f;
        tracksFor(k).foot(b.position + side * hop, glm::vec3(0, 1, 0), b.yaw, weather::TrackKind::Bird, 0.7f, tg, now, id);
    }

    // Healing. Mud: heavy rain melts the prints' edges over hours, otherwise
    // they last a couple of days. Sand: rain pocks them away, wind slumps
    // dry sand in within minutes in a gale.
    {
        const weather::WeatherHere wh = wx.at(me);
        const float wind = glm::length(wh.wind);
        if (m_mudTracks.count())
            m_mudTracks.step(kStep, 0.08f + wh.rainRate * 0.12f, 0.0f);
        if (m_sandTracks.count())
            m_sandTracks.step(kStep, 0.3f + wh.rainRate * 0.5f + std::max(wind - 5.0f, 0.0f) * 0.6f, 0.0f);
    }
    // Every few seconds: drop prints far behind, under snow, or in the swash.
    m_softPrune -= kStep;
    if (m_softPrune <= 0.0f) {
        m_softPrune = 3.0f;
        auto gone = [&](const weather::TrackMark& m) {
            if (now - m.made < 20.0f)
                return false; // fresh: never dropped at once
            if (glm::length(glm::vec2(m.position.x - me.x, m.position.z - me.z)) > 600.0f)
                return true;
            return wx.groundAt(m.position).snowDepth > 0.02f; // buried (the snow's own tracks take over)
        };
        m_mudTracks.prune(gone);
        m_sandTracks.prune([&](const weather::TrackMark& m) {
            // Waves run up the beach to about a metre over still water: low prints wash out within a minute.
            if (m.position.y < kWaterLevel + 0.7f && now - m.made > 40.0f)
                return true;
            return gone(m);
        });
    }
}

void Simulation::demoGroundTracks(const glm::vec3& centre, bool sand)
{
    // A walker's trail, a deer crossing it, a car's ruts and someone who fell:
    // the screenshot for trees T13 (as demoTracks does in the snow).
    weather::SnowTracks& t = sand ? m_sandTracks : m_mudTracks;
    const float now = m_time;
    weather::TrackGround tg;
    tg.snow = true;
    tg.fresh = 1.0f;
    tg.depth = sand ? 0.05f : 0.08f;
    auto ground = [&](float x, float z) { return glm::vec3(x, m_world->groundHeight({x, z}), z); };
    for (int i = 0; i < 40; ++i) {
        const float s = float(i) * 0.36f;
        const glm::vec3 p = ground(centre.x + std::sin(s * 0.06f) * 6.0f - 3.0f, centre.z + 4.0f + s);
        const float yaw = std::atan2(std::cos(s * 0.06f) * 0.36f, 1.0f);
        const glm::vec3 side(std::cos(yaw), 0.0f, -std::sin(yaw));
        const bool left = (i & 1) == 0;
        const glm::vec3 at = p + side * (left ? 0.1f : -0.1f);
        t.foot(at, groundNormalAt({at.x, at.z}), yaw + (left ? 0.12f : -0.12f), left ? weather::TrackKind::BootLeft : weather::TrackKind::BootRight,
               1.05f, tg, now, 0);
        m_trample.touch(0xDF1000u, at, 0.32f, trees::PushKind::Foot);
    }
    for (int i = 0; i < 26; ++i) {
        const glm::vec3 p = ground(centre.x - 9.0f + float(i) * 0.75f, centre.z + 14.0f - float(i) * 0.2f);
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            const glm::vec3 at = p + glm::vec3(0.0f, 0.0f, float(s2) * 0.11f);
            t.foot(at, groundNormalAt({at.x, at.z}), 1.31f, weather::TrackKind::Hoof, 1.0f, tg, now, 1);
        }
    }
    for (int w = 0; w < 2; ++w) {
        const uint32_t key = 0xDF0000u + uint32_t(w);
        for (int i = 0; i <= 300; ++i) {
            const float s = float(i) * 0.1f;
            const glm::vec3 p = ground(centre.x + 4.0f + float(w) * 1.6f + std::sin(s * 0.05f) * 2.0f, centre.z + 2.0f + s);
            t.tyre(key, p, groundNormalAt({p.x, p.z}), {0, 0, 1}, 0.24f, tg, now);
            m_trample.touch(key, p, 0.38f, trees::PushKind::Tyre);
        }
        t.tyreLifted(key);
    }
    const glm::vec3 body = ground(centre.x - 2.0f, centre.z + 9.0f);
    t.foot(body, groundNormalAt({body.x, body.z}), 0.4f, weather::TrackKind::Body, 1.0f, tg, now, 2);
    m_trample.touch(0xDF2000u, body, 0.8f, trees::PushKind::Body);
    for (int i = 0; i < 14; ++i) {
        const glm::vec3 p = ground(centre.x - 4.0f + float(i) * 0.09f, centre.z + 6.0f + std::sin(float(i)) * 0.05f);
        t.foot(p, glm::vec3(0, 1, 0), 1.5f, weather::TrackKind::Bird, 0.7f, tg, now, 3);
    }
}

} // namespace sandbox
