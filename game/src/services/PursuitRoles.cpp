// Car chase roles (AI5): who chases, who cuts the suspect off, who runs a street
// over. EmergencyServices::stepChaseRoles hands out the roles about once a
// second; chaseRoleDrives drives the Intercept and Parallel ones (Lead and
// Follow chase as before: Services.cpp, PursuitTactics.cpp).
//
// What it's modelled on:
//   * Real pursuit policy: the primary unit calls the chase, a secondary backs
//     it up; other units don't join the line (a conga line of cruisers is the
//     classic way pursuits end in crashes) but "parallel" on nearby streets and
//     position ahead at likely routes, ready to take over or lay spikes.
//   * Predicting the escape route: a car flat out on a straight street goes
//     straight on; the junctions ahead of it are scored by when it gets there.
//     A unit only goes for one it can reach (by its own route across the grid,
//     TrafficSystem::driveTime) with seconds to spare.
//   * Always a way out: an interceptor waits in the mouth of the side street,
//     nose to the junction. It never closes the suspect's road (that's a
//     roadblock, from 4 stars, PursuitTactics.cpp); it pulls out behind them
//     and takes up the chase as they go through.

#include "Places.h"
#include "RadioScript.h"
#include "Services.h"
#include "../Streets.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>
#include <vector>

namespace sandbox {

namespace {

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }

using Role = ServiceUnit::ChaseRole;

// The junctions straight on ahead of the suspect along the street they're on, and
// when they'd get to each.
struct Ahead {
    int lx = 0, lz = 0;
    glm::vec2 centre{0.0f};
    float eta = 0.0f;   // seconds at the speed they're doing
    float along = 0.0f; // metres
};

Heading headingOf(glm::vec2 d)
{
    if (std::abs(d.x) > std::abs(d.y))
        return d.x > 0.0f ? Heading::PosX : Heading::NegX;
    return d.y > 0.0f ? Heading::PosZ : Heading::NegZ;
}

std::vector<Ahead> junctionsAhead(const World& w, glm::vec2 pos, glm::vec2 travel, float speed, int most)
{
    std::vector<Ahead> out;
    const Heading h = headingOf(travel);
    const glm::vec2 dir = headingDir(h);
    // Only along a street (not cutting across a block or a field).
    if (std::abs(glm::dot(travel, dir)) < 0.8f)
        return out;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = pos - w.origin() - glm::vec2(rw * 0.5f);
    int lx = int(std::round(rel.x / pitch)), lz = int(std::round(rel.y / pitch));
    if (glm::dot(streets::junctionCentre(w, lx, lz) - pos, dir) < 6.0f)
        step(lx, lz, h);
    for (int k = 0; k < most; ++k) {
        int bx = lx, bz = lz;
        step(bx, bz, opposite(h)); // the road into this junction must be there
        if (streets::roadFrom(w, bx, bz, h) == RoadKind::None)
            break;
        Ahead a;
        a.lx = lx;
        a.lz = lz;
        a.centre = streets::junctionCentre(w, lx, lz);
        a.along = glm::dot(a.centre - pos, dir);
        a.eta = a.along / std::max(speed, 6.0f);
        out.push_back(a);
        step(lx, lz, h);
    }
    return out;
}

float yawFacing(glm::vec2 d) { return std::atan2(d.x, d.y); }

} // namespace

void EmergencyServices::dropChaseRole(ServiceUnit& u, TrafficAgent* a, float time)
{
    if (u.chaseRole == Role::Intercept && a) {
        a->orders.parkAcross = false;
        a->hold = false;
    }
    u.chaseRole = Role::Lead;
    u.roleSince = time;
    u.roleInPlace = false;
    u.roleSide = 0;
}

void EmergencyServices::stepChaseRoles(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time)
{
    const glm::vec2 suspect = player.car ? xz(player.car->current.position) : xz(player.feet);
    const glm::vec2 vel = xz(player.velocity);
    const float speed = glm::length(vel);
    const bool on = chaseRoles && m_wanted.active() && m_wanted.hot(time) && m_wanted.stars() >= 2 && player.car && speed > 5.0f;
    // Who could take a role: police cars after the suspect (chasing, or on their way).
    auto inChase = [&](const ServiceUnit& u) {
        return u.kind == UnitKind::Police && !u.k9 && !u.army && u.incident == 0 && !u.patrol &&
               (u.phase == ServiceUnit::Phase::Pursuit || u.phase == ServiceUnit::Phase::Driving);
    };
    for (const auto& up : m_units) {
        ServiceUnit& u = *up;
        if (u.chaseRole != Role::Lead && (!on || !inChase(u)))
            dropChaseRole(u, traffic.findAgent(u.agent), time);
    }
    if (!on || time < m_chaseRolesAt)
        return;
    m_chaseRolesAt = time + 1.0f;
    const auto started = std::chrono::steady_clock::now();
    ++m_chaseStats.plans;
    const glm::vec2 travel = vel / speed;
    const glm::vec2 right = rightOf(travel);
    const int stars = m_wanted.stars();

    struct Cand {
        ServiceUnit* u;
        TrafficAgent* a;
        glm::vec2 at;
        float dist, along;
    };
    std::vector<Cand> cands;
    for (const auto& up : m_units) {
        ServiceUnit& u = *up;
        TrafficAgent* a = inChase(u) ? traffic.findAgent(u.agent) : nullptr;
        if (!a || a->mode != TrafficAgent::Mode::Driving)
            continue;
        const glm::vec2 at = a->car ? xz(a->car->current.position) : xz(a->position);
        cands.push_back({&u, a, at, glm::length(at - suspect), glm::dot(at - suspect, travel)});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& p, const Cand& q) { return p.dist < q.dist; });

    // The chase itself: the closest one or two behind (the one doing a PIT is always one).
    const int chasers = stars >= 4 ? 3 : 2;
    int chasing = 0;
    // (Behind = on their street: a car level with them a street over is a parallel, not a chaser.)
    auto onTheirStreet = [&](const Cand& c) { return std::abs(glm::dot(c.at - suspect, right)) < w.pitch() * 0.4f; };
    for (Cand& c : cands) {
        const bool behind = c.along < 10.0f && c.dist < 120.0f && onTheirStreet(c);
        if (c.u->id == m_pit.unit || (behind && chasing < chasers && c.u->chaseRole != Role::Intercept)) {
            if (c.u->chaseRole == Role::Parallel)
                dropChaseRole(*c.u, c.a, time);
            c.u->chaseRole = chasing == 0 ? Role::Lead : Role::Follow;
            ++chasing;
            c.a = nullptr; // taken
        } else if (c.u->phase == ServiceUnit::Phase::Pursuit && (c.u->chaseRole == Role::Lead || c.u->chaseRole == Role::Follow)) {
            // The rest hang back instead of joining the line: one he has just turned round
            // past, one coming up a side street, one still catching up from blocks away
            // (it closes in to 30 m behind, and takes a chase slot when one comes free).
            c.u->chaseRole = Role::Trail;
        }
    }

    // Cutting them off: the junctions straight on ahead that a car could get to first.
    const int maxIntercepts = stars >= 4 ? 2 : stars >= 3 ? 2 : 1;
    int intercepting = 0, parallel = 0;
    std::vector<glm::vec2> taken;
    for (const Cand& c : cands)
        if (c.u->chaseRole == Role::Intercept) {
            ++intercepting;
            taken.push_back(c.u->roleAt);
        } else if (c.u->chaseRole == Role::Parallel) {
            ++parallel;
        }
    const std::vector<Ahead> ahead = junctionsAhead(w, suspect, travel, speed, 9);
    // Only junctions 5-20 s off: nearer and nobody makes it; further and the suspect has
    // turned by then. At most three of them (each is a route field over the grid, cached).
    std::vector<const Ahead*> targets;
    for (const Ahead& j : ahead)
        if (j.eta > 5.0f && j.eta < 20.0f && targets.size() < 3)
            targets.push_back(&j);
    // Each new route field is a search over the whole grid (a few ms): one per plan, the rest
    // wait for the next plan (a second later) unless already known.
    int newFields = 0;
    for (const Cand& c : cands) {
        if (!c.a || intercepting >= maxIntercepts || targets.empty())
            break;
        if (c.u->chaseRole == Role::Intercept || c.u->chaseRole == Role::Parallel || c.dist > 700.0f || time - c.u->roleSince < 6.0f ||
            (c.along < 10.0f && onTheirStreet(c)))
            continue;
        for (const Ahead* j : targets) {
            bool used = false;
            for (glm::vec2 t : taken)
                used |= glm::length(t - j->centre) < 1.0f;
            if (used)
                continue;
            if (!traffic.routeKnown(w, j->centre)) {
                if (newFields >= 1)
                    continue;
                ++newFields;
            }
            // On lights and siren a car beats the plain drive time a little.
            // (Never better than straight there at 15 m/s: the grid estimate is rough close by.)
            const float eta = std::max(traffic.driveTime(w, *c.a, j->centre) * 0.9f, glm::length(j->centre - c.at) / 15.0f);
            if (eta + 4.0f > j->eta)
                continue;
            ServiceUnit& u = *c.u;
            u.chaseRole = Role::Intercept;
            u.roleSince = time;
            u.roleAt = j->centre;
            u.roleEta = eta;
            u.roleInPlace = false;
            u.roleReplan = -1e9f;
            // Wait in the side street on the side it comes from, nose to the junction,
            // in its own lane: the suspect's road stays open.
            const glm::vec2 crossDir = rightOf(headingDir(headingOf(travel)));
            float side = glm::dot(c.at - j->centre, crossDir) >= 0.0f ? 1.0f : -1.0f;
            const Heading out = headingOf(crossDir * side);
            if (streets::roadFrom(w, j->lx, j->lz, out) == RoadKind::None)
                side = -side;
            const glm::vec2 into = -crossDir * side; // facing the junction
            const float back = w.roadWidth() * 0.5f + 8.0f;
            u.roleWait = j->centre - into * back + rightOf(into) * streets::laneOffset(w);
            u.roleWaitYaw = yawFacing(into);
            taken.push_back(j->centre);
            ++intercepting;
            ++m_chaseStats.intercepts;
            if (time - u.radioAt > 6.0f) {
                u.radioAt = time;
                const glm::vec3 j3{j->centre.x, 0.0f, j->centre.y};
                unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", I'll get ahead of him. Cutting him off at ", ", I'm a couple blocks over, I can beat him to ",
                                                                            ", show me heading him off at "}) +
                                      services::radioPlace(w, j3) + ".");
            }
            break;
        }
    }

    // A street over, either side, level with them: from 3 stars, for cars close enough.
    if (stars >= 3) {
        bool sideTaken[2] = {false, false};
        for (const Cand& c : cands)
            if (c.u->chaseRole == Role::Parallel)
                sideTaken[c.u->roleSide > 0 ? 1 : 0] = true;
        for (const Cand& c : cands) {
            if (!c.a || parallel >= 2 || c.dist > 260.0f)
                continue;
            if (c.u->chaseRole != Role::Lead && c.u->chaseRole != Role::Follow && c.u->chaseRole != Role::Trail)
                continue;
            if ((c.along < 10.0f && c.dist < 120.0f && onTheirStreet(c)) || time - c.u->roleSince < 8.0f)
                continue; // (a chaser, or just gave up a role)
            const float lateral = glm::dot(c.at - suspect, right);
            // Level with them or ahead, a street or two over (a car behind on their street
            // only ever catches up as a chaser).
            if (c.along < -50.0f || std::abs(lateral) < w.pitch() * 0.5f || std::abs(lateral) > w.pitch() * 2.5f)
                continue;
            const int s = lateral >= 0.0f ? 1 : -1;
            if (sideTaken[s > 0 ? 1 : 0])
                continue;
            ServiceUnit& u = *c.u;
            u.chaseRole = Role::Parallel;
            u.roleSince = time;
            u.roleSide = s;
            u.roleReplan = -1e9f;
            sideTaken[s > 0 ? 1 : 0] = true;
            ++parallel;
            ++m_chaseStats.parallels;
            if (time - u.radioAt > 6.0f) {
                u.radioAt = time;
                const glm::vec2 off = right * float(s);
                unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", I'll parallel him, one block ", ", I've got the parallel, a block "}) +
                                      compassName(off.x, off.y) + ".");
            }
        }
    }
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - started).count();
    m_chaseStats.worstPlanMs = std::max(m_chaseStats.worstPlanMs, ms);
}

bool EmergencyServices::chaseRoleDrives(const World& w, TrafficSystem& traffic, const PlayerStatus& player, ServiceUnit& u, TrafficAgent& a,
                                        float time)
{
    if (u.chaseRole != Role::Intercept && u.chaseRole != Role::Parallel)
        return false;
    const glm::vec2 suspect = player.car ? xz(player.car->current.position) : xz(player.feet);
    const glm::vec2 vel = xz(player.velocity);
    const float speed = glm::length(vel);
    const glm::vec2 travel = speed > 1.0f ? vel / speed : glm::vec2(0.0f);
    const glm::vec2 carAt = a.car ? xz(a.car->current.position) : xz(a.position);
    u.siren = true;
    a.orders.chase = false;
    a.orders.siren = true;

    if (u.chaseRole == Role::Intercept) {
        const float ahead = glm::dot(u.roleAt - suspect, travel);
        const float off = std::abs(glm::dot(u.roleAt - suspect, rightOf(travel)));
        // Through the junction (or nearly), or gone another way: give it up and chase.
        if (ahead < 22.0f || off > 26.0f || speed < 2.0f || time - u.roleSince > 40.0f) {
            if (ahead < 22.0f && off <= 26.0f && u.roleInPlace)
                ++m_chaseStats.joined;
            else if (ahead < 22.0f && off <= 26.0f)
                ++m_chaseStats.late; // still on its way when they came through
            else
                ++m_chaseStats.called;
            dropChaseRole(u, &a, time);
            return false;
        }
        const float toWait = glm::length(u.roleWait - carAt);
        // Pulled up at the mouth of the side street (or parked): waiting.
        if (a.hold || toWait < 10.0f) {
            if (!a.orders.parkAcross && !a.hold) {
                a.orders.parkAcross = true;
                a.orders.parkAt = u.roleWait;
                a.orders.parkYaw = u.roleWaitYaw;
            }
            if (!u.roleInPlace) {
                u.roleInPlace = true;
                ++m_chaseStats.inPlace;
            }
            return true; // waiting, engine running
        }
        if (a.orders.parkAcross) {
            if (!a.orders.parkAcross) {
                a.orders.parkAcross = true;
                a.orders.parkAt = u.roleWait;
                a.orders.parkYaw = u.roleWaitYaw;
            }
            return true;
        }
        if (time - u.roleReplan > 4.0f) {
            u.roleReplan = time;
            a.hold = false;
            traffic.setDestination(w, a, u.roleWait, true);
        }
        return true;
    }

    // Parallel: one street over, a little ahead of them.
    const glm::vec2 side = rightOf(travel) * float(u.roleSide);
    const float along = glm::dot(carAt - suspect, travel);
    const float lateral = glm::dot(carAt - suspect, side);
    // They turned toward it (now on its street), or it fell well behind: chase.
    if (speed < 2.0f || along < -90.0f || (std::abs(lateral) < w.pitch() * 0.35f && glm::length(carAt - suspect) < 60.0f) ||
        time - u.roleSince > 45.0f) {
        dropChaseRole(u, &a, time);
        return false;
    }
    a.hold = false;
    a.orders.parkAcross = false;
    if (time - u.roleReplan > 1.0f) {
        u.roleReplan = time;
        const glm::vec2 goal = suspect + travel * (speed * 3.0f + 25.0f) + side * w.pitch();
        traffic.setDestination(w, a, goal);
    }
    return true;
}

} // namespace sandbox
