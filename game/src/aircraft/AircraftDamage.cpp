// Aircraft damage: blasts and bullets, rotor blades and propellers torn off, and going up.
//
// Real aircraft are light, thin-skinned structures full of fuel, but big ones are also big: one rocket can bring
// down a helicopter (and has, many times), an airliner takes a lot more. So the damage a hit does goes down with
// the aircraft's size, from a light helicopter's or a light aircraft's 1 to an airliner's 12. What turns is the
// weak part: a blade or a propeller near a blast, or hit often enough, comes off and flies away on its own (a
// main rotor's blade leaves at the speed its middle was turning, ~100 m/s), and the aircraft loses what it gave:
// lift, the tail rotor's hold on the yaw (it spins), a propeller's pull. At full damage, or when it crashes, the
// fuel goes up: a fireball as big as the aircraft is, the wing tanks a moment later, and the wreck burns.
#include "aircraft/Aircraft.h"

#include "aircraft/AircraftPacks.h"
#include "Island.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::aircraft {

namespace {
float hash01(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0xffffffu) / float(0x1000000);
}
bool starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
// How much a hit takes out of it: a light helicopter's 1 .. an airliner's 12.
float toughness(const AircraftDesign& d) { return std::clamp((d.flight ? d.flight->mass : 2000.0f) / 3000.0f, 1.0f, 12.0f); }
bool isTailRotor(const std::string& n) { return n == "tail_rotor" || n == "tail_fan"; }
bool isBlade(const std::string& n) { return starts(n, "main_blade_") || starts(n, "left_blade_") || starts(n, "right_blade_"); }
bool isPropeller(const std::string& n) { return n == "propeller" || n == "propeller_L" || n == "propeller_R" || starts(n, "propeller_") && n.find("lever") == std::string::npos && n.find("pitch") == std::string::npos; }
} // namespace

bool Aircraft::hasLost(const std::string& piece) const { return std::find(lost.begin(), lost.end(), piece) != lost.end(); }

bool AircraftSystem::tearsOff(const std::string& n) { return isBlade(n) || isTailRotor(n) || isPropeller(n); }

void AircraftSystem::tearOff(Aircraft& a, size_t piece, const glm::vec3& kick)
{
    const AirPackInfo* info = this->info(a);
    if (!info || piece >= info->pieces.size())
        return;
    const AirPiece& p = info->pieces[piece];
    if (a.hasLost(p.name))
        return;
    a.lost.push_back(p.name);
    Debris d;
    d.aircraft = a.id;
    d.model = a.model;
    d.piece = int(piece);
    d.pivot = p.pivot;
    // A blade leaves with the rotor still turning, so it flies off the way its middle was moving: square to the
    // way it lies (at its rest angle, out from the hub), at omega r/2.
    const FlightSpec* f = design(a).flight;
    glm::vec3 tangential(0.0f);
    if (isBlade(p.name) && f && f->rotor.present) {
        glm::vec3 out = p.pivot - f->rotor.hub;
        out.y = 0.0f;
        out = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec3(1.0f, 0.0f, 0.0f);
        const float w = f->rotor.omega * a.state.rotorSpeed;
        tangential = a.rotation * (glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out) * (w * 0.5f * f->rotor.radius));
        d.spin = a.rotation * glm::vec3(0.0f, w * 0.6f, 0.0f);
    } else {
        // A propeller or a tail rotor: thrown off with its own turn.
        d.spin = a.rotation * (p.axis * (20.0f + 30.0f * a.state.n1[0]));
    }
    d.centre = a.toWorld(p.pivot);
    d.velocity = a.velocity + glm::cross(a.angularVelocity, d.centre - a.position) + tangential + kick;
    d.rotation = a.rotation;
    d.born = m_time;
    m_debris.push_back(d);
    // Every piece under it goes with it (the hub's blades with a hub), but stays drawn as one with it.
    for (size_t i = 0; i < info->pieces.size(); ++i)
        if (info->pieces[i].parentIndex == int(piece))
            a.lost.push_back(info->pieces[i].name);
    char line[200];
    std::snprintf(line, sizeof(line), "Aircraft %u (%s): its %s tore off", a.id, design(a).name.c_str(), p.name.c_str());
    redline::log::info(line);
}

void AircraftSystem::destroy(Aircraft& a, const std::string& by)
{
    if (a.wrecked)
        return;
    a.wrecked = true;
    a.wreckedAt = m_time;
    a.wreckedBy = by;
    a.damage = 1.0f;
    a.pilot.standDown();
    const AirPackInfo* info = this->info(a);
    const float length = info ? std::max(info->length(), 4.0f) : 12.0f;
    const float span = info ? std::max(info->boundsHi.x - info->boundsLo.x, 4.0f) : 12.0f;
    const glm::vec3 mid = info ? 0.5f * (info->boundsLo + info->boundsHi) : glm::vec3(0.0f);
    // The fuel: a fireball as big as the aircraft (a car's is 9 m), then the wing tanks a moment later.
    const float r = std::clamp(6.0f + 0.35f * std::max(length, span), 10.0f, 34.0f);
    m_booms.push_back({a.toWorld(mid), r, 18.0f, m_time});
    if (span > 8.0f) {
        m_booms.push_back({a.toWorld(mid + glm::vec3(0.3f * span, 0.0f, 0.0f)), 0.7f * r, 16.0f, m_time + 0.35f});
        m_booms.push_back({a.toWorld(mid - glm::vec3(0.3f * span, 0.0f, 0.0f)), 0.7f * r, 16.0f, m_time + 0.7f});
    }
    if (length > 25.0f)
        m_booms.push_back({a.toWorld(mid + glm::vec3(0.0f, 0.0f, -0.3f * length)), 0.6f * r, 14.0f, m_time + 1.1f});
    // Whatever still turns flies off.
    if (info)
        for (size_t i = 0; i < info->pieces.size(); ++i)
            if (tearsOff(info->pieces[i].name) && !a.hasLost(info->pieces[i].name)) {
                const glm::vec3 out = a.rotation * (info->pieces[i].pivot - mid);
                const glm::vec3 kick = (glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec3(0, 1, 0)) * (8.0f + 10.0f * hash01(a.id * 31u + uint32_t(i)));
                tearOff(a, i, kick + glm::vec3(0.0f, 6.0f, 0.0f));
            }
    char line[200];
    std::snprintf(line, sizeof(line), "Aircraft %u (%s) went up %s", a.id, design(a).name.c_str(), by.c_str());
    redline::log::info(line);
}

std::vector<AircraftSystem::Boom> AircraftSystem::takeBooms()
{
    std::vector<Boom> due;
    for (size_t i = 0; i < m_booms.size();) {
        if (m_booms[i].when <= m_time) {
            due.push_back(m_booms[i]);
            m_booms.erase(m_booms.begin() + long(i));
        } else {
            ++i;
        }
    }
    return due;
}

void AircraftSystem::blast(const glm::vec3& centre, float radius, float strength)
{
    for (const auto& ap : m_aircraft) {
        Aircraft& a = *ap;
        if (a.wrecked)
            continue;
        const AirPackInfo* info = this->info(a);
        if (!info)
            continue;
        // How far from its skin: the distance to its bounding box.
        const glm::vec3 l = a.toLocal(centre);
        const float dist = glm::length(l - glm::clamp(l, info->boundsLo, info->boundsHi));
        if (dist > radius)
            continue;
        const float f = 1.0f - dist / radius;
        a.damage += strength * f * f / (14.0f * toughness(design(a)));
        // What turns, near the blast: torn off (a blade or a propeller within half the blast's reach of it).
        for (size_t i = 0; i < info->pieces.size(); ++i) {
            const AirPiece& p = info->pieces[i];
            if (!tearsOff(p.name) || a.hasLost(p.name))
                continue;
            glm::vec3 at = a.toWorld(p.pivot);
            if (isBlade(p.name) && design(a).flight && design(a).flight->rotor.present) {
                // (A blade's middle: half a rotor's radius out from the hub, the way it lies at rest.)
                glm::vec3 out = p.pivot - design(a).flight->rotor.hub;
                out.y = 0.0f;
                if (glm::length(out) > 1e-3f)
                    at = a.toWorld(p.pivot + glm::normalize(out) * 0.5f * design(a).flight->rotor.radius);
            }
            const float pd = glm::length(at - centre);
            const float pf = 1.0f - pd / (0.6f * radius);
            if (pf > 0.0f && pf * strength > 4.0f + 6.0f * hash01(a.id * 977u + uint32_t(i) * 131u + uint32_t(m_time * 60.0f))) {
                const glm::vec3 away = pd > 1e-3f ? (at - centre) / pd : glm::vec3(0, 1, 0);
                tearOff(a, i, away * (strength * pf * 1.5f));
            }
        }
        // And the airframe itself, shoved (its own mass, not a car's).
        if (a.damage >= 1.0f)
            destroy(a, "in an explosion");
    }
}

void AircraftSystem::bulletHit(const glm::vec3& point, float damage)
{
    for (const auto& ap : m_aircraft) {
        Aircraft& a = *ap;
        if (a.wrecked)
            continue;
        const AirPackInfo* info = this->info(a);
        if (!info)
            continue;
        const glm::vec3 l = a.toLocal(point);
        const float margin = 0.4f;
        const FlightSpec* f = design(a).flight;
        // On the rotor's disc (a blade where it was hit: the disc is mostly air, so about a hit in five finds one).
        if (f && f->rotor.present) {
            const glm::vec3 h = l - f->rotor.hub;
            if (std::abs(h.y) < 0.5f && glm::length(glm::vec2(h.x, h.z)) < f->rotor.radius) {
                a.rotorDamage += damage / 280.0f;
                continue;
            }
        }
        if (glm::length(l - glm::clamp(l, info->boundsLo, info->boundsHi)) > margin)
            continue;
        // The tail rotor or a propeller, hit close by.
        for (size_t i = 0; i < info->pieces.size(); ++i) {
            const AirPiece& p = info->pieces[i];
            if ((isTailRotor(p.name) || isPropeller(p.name)) && !a.hasLost(p.name) && glm::length(l - p.pivot) < 1.2f)
                a.tailDamage += damage / 160.0f;
        }
        a.damage += damage / (320.0f * toughness(design(a)));
        if (a.damage >= 1.0f)
            destroy(a, "under gunfire");
    }
}

// Once a step: what the damage does to how it flies.
void AircraftSystem::stepDamageState(Aircraft& a)
{
    const AirPackInfo* info = this->info(a);
    if (!info)
        return;
    // A rotor shot through enough: a blade lets go, then another.
    while (a.rotorDamage >= 1.0f) {
        a.rotorDamage -= 1.0f;
        for (size_t i = 0; i < info->pieces.size(); ++i)
            if (isBlade(info->pieces[i].name) && !a.hasLost(info->pieces[i].name)) {
                tearOff(a, i, glm::vec3(0.0f, 4.0f, 0.0f));
                break;
            }
    }
    while (a.tailDamage >= 1.0f) {
        a.tailDamage -= 1.0f;
        for (size_t i = 0; i < info->pieces.size(); ++i)
            if ((isTailRotor(info->pieces[i].name) || isPropeller(info->pieces[i].name)) && !a.hasLost(info->pieces[i].name)) {
                tearOff(a, i, a.rotation * glm::vec3(0.0f, 2.0f, 0.0f));
                break;
            }
    }
    // What's left: a rotor missing a blade shakes itself apart and gives no lift worth having; no tail rotor,
    // nothing holds the yaw against the rotor's torque; a propeller gone, its share of the pull with it.
    int blades = 0, bladesLost = 0, props = 0, propsLost = 0;
    bool tail = false, tailLost = false;
    for (const AirPiece& p : info->pieces) {
        if (isBlade(p.name))
            ++blades, bladesLost += a.hasLost(p.name);
        if (isPropeller(p.name))
            ++props, propsLost += a.hasLost(p.name);
        if (isTailRotor(p.name))
            tail = true, tailLost = tailLost || a.hasLost(p.name);
    }
    a.state.rotorGone = blades > 0 && bladesLost > 0;
    a.state.tailRotorGone = tail && tailLost;
    a.state.thrustLeft = props > 0 ? float(props - propsLost) / float(props) : 1.0f;
}

void AircraftSystem::stepDebris(float dt)
{
    for (Debris& d : m_debris) {
        if (d.lying)
            continue;
        d.velocity.y -= 9.81f * dt;
        // Air: a blade is a wing, so it flutters down slower than it would fall (a crude drag on it).
        d.velocity *= std::exp(-0.08f * dt);
        d.centre += d.velocity * dt;
        const float w = glm::length(d.spin);
        if (w > 1e-4f)
            d.rotation = glm::normalize(glm::angleAxis(w * dt, d.spin / w) * d.rotation);
        d.spin *= std::exp(-0.25f * dt);
        const float ground = groundHeight ? std::max(groundHeight(d.centre.x, d.centre.z), kWaterLevel - 0.3f) : 0.0f;
        if (d.centre.y < ground + 0.15f) {
            d.centre.y = ground + 0.15f;
            if (std::abs(d.velocity.y) > 4.0f) {
                // A bounce, then it skids: lies flat on whatever it hit.
                d.velocity = glm::vec3(d.velocity.x * 0.4f, -d.velocity.y * 0.25f, d.velocity.z * 0.4f);
                d.spin *= 0.4f;
            } else {
                d.lying = true;
                d.velocity = glm::vec3(0.0f);
                d.spin = glm::vec3(0.0f);
                // (Lying flat: its own up turned to the world's, keeping its heading.)
                const glm::vec3 up = d.rotation * glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 axis = glm::cross(up, glm::vec3(0.0f, 1.0f, 0.0f));
                const float s = glm::length(axis);
                if (s > 1e-4f)
                    d.rotation = glm::normalize(glm::angleAxis(std::asin(std::min(s, 1.0f)) * (glm::dot(up, glm::vec3(0, 1, 0)) < 0 ? -1.0f : 1.0f), axis / s) * d.rotation);
            }
        }
    }
    // Pieces lie for ten minutes, then go (as a wreck's do); at most 200 about.
    m_debris.erase(std::remove_if(m_debris.begin(), m_debris.end(), [&](const Debris& d) { return m_time - d.born > 600.0f; }), m_debris.end());
    if (m_debris.size() > 200)
        m_debris.erase(m_debris.begin(), m_debris.begin() + long(m_debris.size() - 200));
}

} // namespace sandbox::aircraft
