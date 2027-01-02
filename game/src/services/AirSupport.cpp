// The police helicopter: see AirSupport.h.

#include "AirSupport.h"

#include "Places.h"
#include "Services.h"
#include "../Island.h"
#include "../Random.h"
#include "../Streets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }
float wrap(float a) { return std::remainder(a, 2.0f * kPi); }

// The top of whatever stands at `p`. Buildings are only solid near the
// player; further off, a guess from how built up it is.
float topAt(const World& w, const PhysicsWorld& physics, glm::vec2 p, glm::vec2 player)
{
    const float ground = w.groundHeight(p);
    if (glm::length(p - player) < 200.0f) {
        const RayHit hit = physics.castRay({p.x, ground + 700.0f, p.y}, {p.x, ground - 2.0f, p.y});
        return hit.hit ? std::max(hit.point.y, ground) : ground;
    }
    return ground + 25.0f + 230.0f * w.density(p);
}

// Nothing solid between the crew and `to` (bar the last bit: the thing itself).
bool sees(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& to)
{
    const RayHit hit = physics.castRay(eye, to);
    return !hit.hit || (1.0f - hit.fraction) * glm::length(to - eye) < 1.2f;
}

} // namespace

void EmergencyServices::callAir(AirUnit& a, const World& w, const PlayerStatus& player)
{
    // Dev menu, flags and checks: overhead right now.
    a.phase = AirUnit::Phase::OnStation;
    a.phaseTime = 0.0f;
    a.fuel = AirUnit::kFuel;
    a.rotor = 1.0f;
    a.top = w.groundHeight(xz(player.feet)) + 25.0f + 230.0f * w.density(xz(player.feet));
    const float r = a.army ? 95.0f : 65.0f, up = a.army ? 43.0f : 25.0f;
    a.position = a.previousPosition = {player.feet.x + r, a.top + up, player.feet.z};
    a.velocity = {0.0f, 0.0f, 20.0f};
    a.yaw = a.previousYaw = 0.0f;
    a.orbit = 0.0f;
    a.lightAim = a.previousLightAim = player.feet;
    a.probeIn = 0.0f;
    ++a.sorties;
}

void EmergencyServices::stepAir(AirUnit& a, bool& request, const World& w, const PhysicsWorld& physics, const PlayerStatus& player,
                                float time, float dt, ServiceEvents& out)
{
    using P = AirUnit::Phase;
    const std::string name = a.army ? "Guard Six" : "Air One";
    if (!a.based) {
        // Air One: the roof behind the 1st District. Guard Six: the pad on the parade ground at Fort Ironclad.
        const Station* home = nullptr;
        for (const Station& s : services::stations(w)) {
            if (a.army ? s.kind == StationKind::Army && (!home || s.name.find("Fort") != std::string::npos)
                       : s.kind == StationKind::Police && (!home || s.name.find("P.D. 1st District") != std::string::npos))
                home = &s;
        }
        if (!home)
            return;
        const glm::vec2 p = home->door - glm::vec2(std::sin(home->yaw), std::cos(home->yaw)) * (a.army ? 45.0f : 20.0f);
        a.pad = {p.x, w.groundHeight(p) + (a.army ? 1.5f : 14.0f), p.y};
        a.based = true;
        a.position = a.previousPosition = a.pad;
        a.yaw = a.previousYaw = home->yaw;
    }
    const glm::vec2 me = xz(player.feet);
    // On the station's roof, once there's a roof to stand on.
    if (!a.army && glm::length(xz(a.pad) - me) < 180.0f && std::fmod(time, 2.0f) < dt) {
        a.pad.y = topAt(w, physics, xz(a.pad), me) + 1.5f;
        if (a.phase == P::Parked || a.phase == P::SpoolUp)
            a.position.y = a.previousPosition.y = a.pad.y;
    }
    if (request) {
        request = false;
        callAir(a, w, player);
    }
    a.previousPosition = a.position;
    a.previousYaw = a.yaw;
    a.previousLightAim = a.lightAim;
    a.phaseTime += dt;

    // ---- Shot down: falling, then a wreck burning where it came down ----
    if (!a.hurt.flying()) {
        a.lightOn = a.eyesOn = false;
        a.spotted = 0.0f;
        if (a.hurt.down) {
            if (!a.hurt.told) {
                a.hurt.told = true;
                dispatchSays(time + 0.5f, a.army ? "Mayday, mayday! Guard Six is hit, we're going down!"
                                                 : "Mayday, mayday, Air One is going down! We're hit!", true);
            }
            const float ground = w.groundHeight(xz(a.position));
            const bool water = ground < kWaterLevel - 0.3f;
            // Roofs are solid round the player; further off, the ground.
            float floorY = std::max(ground, kWaterLevel);
            if (glm::length(xz(a.position) - me) < 200.0f) {
                const RayHit hit = physics.castRay(a.position + glm::vec3(0.0f, -1.6f, 0.0f), {a.position.x, ground - 2.0f, a.position.z});
                if (hit.hit)
                    floorY = std::max(floorY, hit.point.y);
            }
            heli::stepDown(a.hurt, a.position, a.velocity, a.yaw, a.pitch, a.roll, a.rotor, floorY, water, dt, time, m_airDebris);
        } else if (a.hurt.inWater) {
            a.position.y = std::max(a.position.y - 0.4f * dt, kWaterLevel - 3.5f); // sinking
        }
        if (a.hurt.boom) {
            a.hurt.boom = false;
            out.explosions.push_back(a.position);
        }
        if (a.hurt.wrecked && time - a.hurt.wreckedAt > 300.0f) {
            // The department gets another one in (and it takes a while before it flies).
            a.hurt = heli::Hurt();
            a.phase = P::Parked;
            a.position = a.previousPosition = a.pad;
            a.velocity = glm::vec3(0.0f);
            a.pitch = a.roll = a.rotor = 0.0f;
            a.nextAt = time + 600.0f;
        }
        return;
    }
    const bool windy = glm::length(player.wind) > AirUnit::kTooWindy;
    auto go = [&](P p) {
        a.phase = p;
        a.phaseTime = 0.0f;
    };

    // ---- Up and down again ----
    const bool wantedUp = airSupport && hasAirInYear() && m_wanted.active() && m_wanted.stars() >= (a.army ? WantedLevel::kArmyStars : 3);
    switch (a.phase) {
    case P::Parked:
        a.rotor = std::max(0.0f, a.rotor - dt / 25.0f);
        if (wantedUp && time >= a.nextAt && m_mode != DispatchMode::Down) {
            if (windy) {
                a.nextAt = time + 120.0f;
                dispatchSays(time + 2.0f, a.army ? "Be advised, the Guard can't fly, high winds." : "Be advised, air support is grounded, high winds.");
                break;
            }
            go(P::SpoolUp);
            a.fuel = AirUnit::kFuel;
            a.top = a.pad.y;
            dispatchSays(time + (a.army ? 4.0f : 2.0f),
                         a.army ? radio::pick(m_radioSeed++, {"Guard Six is spinning up at Fort Ironclad. Gunship inbound.",
                                                              "Fort Ironclad's launching Guard Six.", "The Guard's putting Guard Six up out of Ironclad."})
                                : radio::pick(m_radioSeed++, {"Air One is spooling up at the 1st District.", "Air One's getting airborne.",
                                                              "Requesting air. Air One is lifting off.", "Air One is up and heading your way."}));
        }
        break;
    case P::SpoolUp:
        a.rotor = std::min(1.0f, a.rotor + dt / 20.0f);
        if (!wantedUp) {
            go(P::Parked);
        } else if (a.rotor >= 1.0f) {
            go(P::Enroute);
            ++a.sorties;
        }
        break;
    case P::Enroute:
        if (!wantedUp || windy) {
            go(P::Returning);
        } else if (glm::length(xz(a.position) - xz(m_wanted.lastKnown())) < 130.0f) {
            go(P::OnStation);
            a.lightAim = a.previousLightAim = m_wanted.lastKnown();
            dispatchSays(time, a.army ? radio::pick(m_radioSeed++, {"Guard Six is on station. Weapons free.", "Guard Six is overhead."})
                                      : radio::pick(m_radioSeed++, {"Air One is overhead.", "Air One is on scene, lighting it up.",
                                                                    "Air One, over the area now."}),
                         false, true);
        }
        break;
    case P::OnStation:
        a.fuel -= dt;
        if (!airSupport || !hasAirInYear() || !m_wanted.active() || windy || a.fuel <= 0.0f) {
            go(P::Returning);
            a.nextAt = time + AirUnit::kRefuel;
            if (m_wanted.active())
                dispatchSays(time, windy ? name + " is breaking off, the wind's too high."
                                         : name + " is low on fuel and heading back." +
                                               (a.army ? std::string() : std::string(" Ground units, you're on your own.")),
                             true);
        }
        break;
    case P::Returning: break;
    }
    if (a.phase == P::Parked || a.phase == P::SpoolUp) {
        a.lightOn = a.eyesOn = false;
        a.velocity = glm::vec3(0.0f);
        a.pitch = a.roll = 0.0f;
        return;
    }

    // ---- What the crew can see ----
    const bool dark = player.daylight < 0.3f;
    bool seen = false;
    if (a.phase == P::OnStation) {
        const glm::vec3 eye = a.position - glm::vec3(0.0f, 1.2f, 0.0f);
        const glm::vec3 to = player.chest + glm::vec3(0.0f, player.car ? 0.6f : 0.4f, 0.0f);
        bool clear = false;
        if (glm::length(to - eye) < 480.0f && !player.hidden && m_wanted.active()) {
            clear = sees(physics, eye, to);
            // A whole car is a lot to hide behind a branch or a sign: either end will do.
            if (player.car) {
                const glm::vec3 along = player.car->current.rotation * glm::vec3(0.0f, 0.0f, 1.9f);
                clear = clear || sees(physics, eye, to + along) || sees(physics, eye, to - along);
            }
        }
        // Already following them, or working out whether that's them.
        // (The gunship's crew is on Air One's frequency: when Air One has them, so do they.)
        // A car they've been following and lost for a moment (under a bridge, behind a tower) is
        // the same car when it comes out: the crew knows its colour and roof, so it's picked up at
        // once, not identified from scratch. Someone on foot blends back in sooner.
        const bool following = time - a.lastSaw < (player.car ? 15.0f : 2.5f) || (a.army && m_air.eyesOn);
        const bool lit = glm::length(me - xz(a.lightAim)) < AirUnit::kLightRadius;
        const float vis = player.car ? 1.0f : std::clamp(player.visibility, 0.2f, 1.2f);
        // Outside the beam: headlights give a car away, one running dark is as hard as someone on foot.
        const float light = !dark || lit ? 1.0f : player.car && !player.darkCar ? 0.4f : 0.12f;
        if (clear)
            a.spotted += dt * (following ? 4.0f : m_wanted.match(player.description, time) * 0.5f * vis * light);
        else
            a.spotted = std::max(0.0f, a.spotted - dt * 0.8f);
        if (clear && a.spotted > 0.9f) {
            a.spotted = 1.0f;
            seen = true;
        }
    }
    const bool had = a.eyesOn;
    if (seen) {
        a.lastSaw = time;
        a.lastHeading = xz(player.velocity);
        m_wanted.sighting(player.feet, time, player.description);
    }
    a.eyesOn = seen || (had && time - a.lastSaw < 2.5f);
    if (a.phase == P::OnStation && m_wanted.active()) {
        if (a.eyesOn && time - a.saidAt > (had ? (a.army ? 30.0f : 17.0f) : 6.0f) && !(a.army && m_air.eyesOn)) {
            a.saidAt = time;
            const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
            const std::string where = st.street.empty() ? services::radioPlace(w, player.feet) : st.street;
            const bool moving = glm::length(xz(player.velocity)) > 2.0f;
            const std::string way = moving ? std::string(compassName(player.velocity.x, player.velocity.z)) + "bound on " : "stopped on ";
            const uint32_t seed = m_radioSeed++;
            dispatchSays(time, (had ? (seed % 2 ? name + " still has him, " : "From " + name + ", suspect is ")
                                    : (seed % 2 ? name + " has the suspect, " : name + " has eyes on him, ")) +
                                   (player.car ? "" : "on foot, ") + way + where +
                                   (st.toward.empty() || !moving ? "" : ", coming up on " + st.toward) + ".",
                         true);
        } else if (had && !a.eyesOn && !(a.army && m_air.eyesOn)) {
            a.saidAt = time;
            dispatchSays(time, m_radioSeed++ % 2 ? name + " lost him, he's gone under something. Units, check the area."
                                                 : name + " has lost visual. He's under cover. Set up a perimeter.",
                         true);
        }
    }

    // Lost them: they can't have got far, and likely the way they were going.
    const glm::vec2 on = a.lastHeading * std::clamp(time - a.lastSaw, 0.0f, 6.0f);
    const glm::vec3 lead = a.eyesOn ? glm::vec3(0.0f) : glm::vec3(on.x, 0.0f, on.y);

    // ---- The searchlight ----
    a.lightOn = dark && a.phase == P::OnStation;
    if (a.phase == P::OnStation) {
        glm::vec3 want = m_wanted.active() ? m_wanted.lastKnown() : player.feet;
        if (a.eyesOn) {
            want = player.feet + glm::vec3(player.velocity.x, 0.0f, player.velocity.z) * 0.25f;
        } else {
            // Sweeping the search area in a wandering figure.
            const float r = std::clamp(m_wanted.searchRadius(time), 12.0f, 70.0f) * 0.9f;
            want += glm::vec3(std::sin(time * 0.31f) * r, 0.0f, std::sin(time * 0.43f + 1.1f) * r);
            want += lead;
        }
        const glm::vec3 d = want - a.lightAim;
        const float len = glm::length(d), move = std::min(len, (a.eyesOn ? 45.0f : 14.0f) * dt);
        if (len > 1e-3f)
            a.lightAim += d / len * move;
    }

    // ---- Flying ----
    glm::vec2 goal = xz(a.pad);
    float fastest = a.army ? 62.0f : 55.0f;
    if (a.phase == P::Enroute) {
        goal = xz(m_wanted.lastKnown());
    } else if (a.phase == P::OnStation) {
        const glm::vec3 c = a.eyesOn ? player.feet + player.velocity * 2.0f : m_wanted.lastKnown() + lead;
        auto spot = [&](float angle, float radius) { return glm::vec2(c.x, c.z) + glm::vec2(std::cos(angle), std::sin(angle)) * radius; };
        // Circling, but between towers most of a circle sees nothing but roofs: the
        // pilot keeps to the stretch of it that looks down into the street.
        a.repositionIn -= dt;
        if (a.repositionIn <= 0.0f) {
            a.repositionIn = 0.7f;
            const glm::vec3 look{c.x, w.groundHeight({c.x, c.z}) + 1.2f, c.z};
            // Nobody in sight: where the streets can be seen along too, as far out as they may have got by now.
            const float lost = a.eyesOn ? 0.0f : m_wanted.sinceSeen(time);
            const float out = std::clamp(lost * 14.0f, 0.0f, 150.0f);
            std::array<glm::vec3, 4> along;
            int streets = 0;
            if (out > 20.0f) {
                const float pitch = w.pitch();
                const glm::vec2 rel = (glm::vec2(c.x, c.z) - w.origin() - glm::vec2(w.roadWidth() * 0.5f)) / pitch;
                const glm::vec2 at = streets::junctionCentre(w, int(std::round(rel.x)), int(std::round(rel.y)));
                for (const glm::vec2 d : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) {
                    // (Down the street itself, level with the spot they were seen at.)
                    const glm::vec2 p = (d.x != 0.0f ? glm::vec2(c.x, at.y) : glm::vec2(at.x, c.z)) + d * out;
                    along[size_t(streets++)] = {p.x, w.groundHeight(p) + 1.2f, p.y};
                }
            }
            float best = -1e9f, bestAngle = a.orbit, bestRadius = a.orbitRadius;
            // (The gunship keeps wider, and higher, than Air One: the two never share a circle.)
            const std::array<float, 3> radii = a.army ? std::array<float, 3>{110.0f, 85.0f, 60.0f} : std::array<float, 3>{65.0f, 40.0f, 18.0f};
            for (float radius : radii)
                for (int i = 0; i < 12; ++i) {
                    const float angle = a.orbit + float(i) * kPi / 6.0f;
                    const glm::vec2 p = spot(angle, radius);
                    const glm::vec3 eye{p.x, std::max(a.position.y, look.y + 75.0f), p.y};
                    float open = sees(physics, eye, look) ? 100.0f : 0.0f;
                    for (int k = 0; k < streets; ++k)
                        open += sees(physics, eye, along[size_t(k)]) ? 60.0f : 0.0f;
                    const float score = open - glm::length(p - xz(a.position)) * 0.4f + radius * 0.15f;
                    if (score > best) {
                        best = score;
                        bestAngle = angle;
                        bestRadius = radius;
                    }
                }
            a.orbit = wrap(bestAngle);
            a.orbitRadius = bestRadius;
        }
        a.orbit += std::min(20.0f / a.orbitRadius, 0.45f) * dt;
        goal = spot(a.orbit, a.orbitRadius);
    }
    const glm::vec2 off = goal - xz(a.position);
    const float dist = glm::length(off);
    const bool landing = a.phase == P::Returning && dist < 25.0f;

    // Over everything in the way, now and for the next few seconds.
    a.top = std::max(a.top - 4.0f * dt, w.groundHeight(xz(a.position)));
    a.probeIn -= dt;
    if (a.probeIn <= 0.0f && !landing) {
        a.probeIn = 0.2f;
        for (float ahead : {0.0f, 1.0f, 2.5f, 4.5f})
            a.top = std::max(a.top, topAt(w, physics, xz(a.position) + xz(a.velocity) * ahead, me));
        a.top = std::max(a.top, topAt(w, physics, goal, me));
    }
    const float ground = w.groundHeight(xz(a.position));
    const float wantY = landing ? a.pad.y : std::max(ground + (a.army ? 92.0f : 75.0f), a.top + (a.army ? 40.0f : 22.0f));
    // Not high enough yet for what's ahead: climb first.
    if (!landing && a.position.y < a.top + 8.0f)
        fastest = a.position.y < a.top ? 0.0f : 10.0f;
    glm::vec2 wantV = off * (a.phase == P::OnStation ? 0.8f : 0.35f);
    if (a.phase == P::OnStation && a.eyesOn)
        wantV += xz(player.velocity);
    if (const float s = glm::length(wantV); s > fastest)
        wantV *= fastest / s;
    glm::vec2 change = wantV - xz(a.velocity);
    const float most = 7.0f * dt;
    if (const float s = glm::length(change); s > most)
        change *= most / s;
    a.velocity.x += change.x;
    a.velocity.z += change.y;
    const float sink = !landing ? 6.0f : dist > 3.0f ? 0.0f : a.position.y - a.pad.y < 12.0f ? 1.6f : 5.0f;
    const float wantUp = std::clamp((wantY - a.position.y) * 0.6f, -sink, 11.0f);
    a.velocity.y += std::clamp(wantUp - a.velocity.y, -5.0f * dt, 5.0f * dt);
    a.position += a.velocity * dt;
    if (landing && dist < 4.0f && a.position.y < a.pad.y + 0.2f) {
        a.position = a.pad;
        go(P::Parked);
        a.nextAt = std::max(a.nextAt, time + 60.0f);
    }

    // Nose the way it's going, tipped the way it's pushing.
    const glm::vec2 v = xz(a.velocity);
    if (glm::length(v) > 3.0f) {
        const float turn = wrap(std::atan2(v.x, v.y) - a.yaw);
        a.yaw = wrap(a.yaw + std::clamp(turn * 1.6f, -1.1f, 1.1f) * dt);
    }
    const glm::vec2 f{std::sin(a.yaw), std::cos(a.yaw)}, push = change / std::max(dt, 1e-4f);
    const float pitch = std::clamp(glm::dot(push, f) * 0.04f + glm::dot(v, f) * 0.0035f, -0.25f, 0.3f);
    const float roll = std::clamp(glm::dot(push, rightOf(f)) * 0.055f, -0.4f, 0.4f);
    const float ease = 1.0f - std::exp(-2.2f * dt);
    a.pitch += (pitch - a.pitch) * ease;
    a.roll += (roll - a.roll) * ease;
    if (a.army)
        airGunner(a, physics, player, time, dt, out);
}

// Guard Six's door gunner: a rifle out of whichever door faces the suspect,
// in bursts, whenever the crew has them in sight. From 100 m up and moving,
// most rounds miss; a car's roof and doors stop some more.
void EmergencyServices::airGunner(AirUnit& a, const PhysicsWorld& physics, const PlayerStatus& player, float time, float dt, ServiceEvents& out)
{
    a.shootIn -= dt;
    if (a.phase != AirUnit::Phase::OnStation || !a.eyesOn || !m_wanted.active() || player.down || a.shootIn > 0.0f)
        return;
    const glm::vec3 to = player.chest - a.position;
    const float dist = glm::length(to);
    if (dist > 300.0f)
        return;
    const glm::vec2 f{std::sin(a.yaw), std::cos(a.yaw)};
    const float side = glm::dot(xz(to), glm::vec2(-f.y, f.x)) > 0.0f ? 1.0f : -1.0f; // +X: the pilot's left
    const glm::vec2 door = glm::vec2(-f.y, f.x) * (1.05f * side);
    const glm::vec3 muzzle = a.position + glm::vec3(door.x, -0.25f, door.y);
    if (!sees(physics, muzzle, player.chest)) {
        a.shootIn = 0.4f;
        return;
    }
    Random rng(hashOf(uint64_t(a.shotsFired), uint64_t(time * 100.0f), 0x6A11u));
    // Five rounds close together, then a pause while the gunner re-aims.
    a.shootIn = (++a.burst % 5 != 0) ? rng.range(0.08f, 0.11f) : rng.range(1.3f, 2.4f);
    ++a.shotsFired;
    const float spread = 0.9f + dist * 0.008f;
    out.rifleShots.push_back({muzzle, player.chest + glm::vec3(rng.range(-spread, spread), rng.range(-0.6f, 0.6f), rng.range(-spread, spread))});
    Disturbance g;
    g.kind = Disturbance::Kind::Gunshot;
    g.position = muzzle;
    g.radius = 150.0f;
    out.disturbances.push_back(g);
    if (time - m_lastShotsOnAir > 20.0f) {
        m_lastShotsOnAir = time;
        dispatchSays(time, radio::pick(m_radioSeed++, {"Guard Six, engaging.", "Guard Six is engaging the suspect."}), true);
    }
    const float speed = glm::length(xz(player.velocity));
    float hit = 0.32f - dist * 0.0008f - speed * 0.008f;
    if (player.car)
        hit *= 0.5f;
    if (rng.chance(std::clamp(hit, 0.04f, 0.35f))) {
        const float dmg = rng.range(14.0f, 24.0f); // 5.56, like the soldiers on the ground
        const float z = rng.range(0.0f, 1.0f);
        out.playerDamage += dmg;
        out.playerHits.push_back({dmg, z < 0.08f ? 0 : z < 0.6f ? 1 : z < 0.8f ? 2 : 3, muzzle, 0u});
    }
}

void EmergencyServices::airBulletHit(const glm::vec3& muzzle, const glm::vec3& end, float damage, float time)
{
    for (AirUnit* a : {&m_air, &m_armyAir}) {
        if (!a->based || (a->phase == AirUnit::Phase::Parked && a->hurt.flying() && a->rotor <= 0.0f && glm::length(a->position - muzzle) > 300.0f))
            continue;
        // (The Guard's gunship is armoured: about twice what Air One takes.)
        heli::bulletHit(a->hurt, a->position, heli::frame(a->yaw, a->pitch, a->roll), a->velocity, a->rotor, muzzle, end,
                        a->army ? damage * 0.5f : damage, time, m_airDebris, ++m_airHits);
    }
}

void EmergencyServices::airBlast(const glm::vec3& centre, float radius, float strength, float time)
{
    for (AirUnit* a : {&m_air, &m_armyAir})
        if (a->based)
            heli::blast(a->hurt, a->position, heli::frame(a->yaw, a->pitch, a->roll), a->velocity, a->rotor, centre, radius,
                        a->army ? strength * 0.7f : strength, time, m_airDebris, ++m_airHits);
}

} // namespace sandbox
