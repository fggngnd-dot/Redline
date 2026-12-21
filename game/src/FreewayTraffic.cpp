// Freeway traffic: cars on the expressways, tollways, parkway and state
// highways (roads/RoadNetwork routes), the part of the traffic system that
// isn't on the street grid.
//
// Each car keeps to a lane of its route (lane 0 the right, slow lane; the
// highest lane next to the median), follows the car ahead with IDM, changes
// lanes with MOBIL (only when it's safe for the car it pulls in front of,
// and only if it's worth it after counting what it costs the others; a
// keep-right bias brings it back over once the left lane is no faster), and
// steers with pure pursuit, looking further ahead the faster it goes. Far
// from the player cars are ghosts moved along the lane; near the player they
// are the same physics cars as on the streets, so they can be hit, crash and
// pile up. Ramps join later (they need the merge and diverge data the roads
// thread adds with interchanges): for now cars enter and leave out of sight.

#include "Traffic.h"

#include "Random.h"
#include "roads/RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/physics/PhysicsWorld.h>

using namespace redline::physics;

namespace sandbox {

namespace {

using roads::Route;
using roads::RouteKind;

constexpr float kLaneW = 3.65f; // as painted (roads/RoadMeshes.cpp)

bool drivable(const Route& r)
{
    return r.spec.kind != RouteKind::Ramp && r.spec.kind != RouteKind::Rail && r.samples.size() >= 2 && r.length > 200.0f;
}

int lanesOf(const Route& r) { return std::max(1, r.spec.lanesEachWay); }

// Centre line to the middle of lane `lane` (0 = outermost).
float laneOffset(const Route& r, int lane)
{
    const int n = lanesOf(r);
    float median = 0.0f, inner = 0.0f, w = 3.6f;
    if (r.spec.kind != RouteKind::Highway) {
        w = kLaneW;
        inner = 1.2f;
        median = std::max(0.4f, r.halfWidth - 3.0f - inner - float(n) * w);
    }
    return median + inner + w * (float(n - 1 - std::clamp(lane, 0, n - 1)) + 0.5f);
}

float laneWidth(const Route& r) { return r.spec.kind == RouteKind::Highway ? 3.6f : kLaneW; }

float limitOf(const Route& r)
{
    // Posted a little under the design speed (drivers then do a bit over it).
    return r.spec.designSpeedKmh / 3.6f * 0.92f;
}

float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

} // namespace

glm::vec2 TrafficSystem::freewayLanePoint(const World& w, int route, int dir, int lane, float s, glm::vec2* travel, float* deck) const
{
    const Route& r = w.roads().routes()[size_t(route)];
    const roads::RouteSample q = r.at(s);
    const glm::vec2 t = q.dir * float(dir);
    if (travel)
        *travel = t;
    if (deck)
        *deck = q.deck;
    return q.p + rightOf(t) * laneOffset(r, lane);
}

void TrafficSystem::spawnFreeway(const World& w, const glm::vec3& centre, bool initial)
{
    if (!freeways)
        return;
    const glm::vec2 c{centre.x, centre.z};
    const auto& routes = w.roads().routes();
    int have = 0;
    for (const auto& a : m_agents)
        have += a->fwRoute >= 0 ? 1 : 0;
    if (have >= maxFreewayCars)
        return;
    for (size_t ri = 0; ri < routes.size() && have < maxFreewayCars; ++ri) {
        const Route& r = routes[ri];
        if (!drivable(r))
            continue;
        // Only routes that come within reach.
        const glm::vec2 lo = glm::max(r.min, c - glm::vec2(ghostRange)), hi = glm::min(r.max, c + glm::vec2(ghostRange));
        if (lo.x > hi.x || lo.y > hi.y)
            continue;
        // How much of this route is within reach (sampled), and so how many cars it should carry.
        float reachable = 0.0f, sLo = 1e30f, sHi = -1e30f;
        for (size_t k = 0; k < r.samples.size(); k += 4) {
            const roads::RouteSample& q = r.samples[k];
            if (glm::length(q.p - c) < ghostRange - 20.0f) {
                sLo = std::min(sLo, q.s);
                sHi = std::max(sHi, q.s);
            }
        }
        if (sHi <= sLo)
            continue;
        reachable = sHi - sLo;
        const int lanes = lanesOf(r);
        const int want = int(reachable / 1000.0f * freewayDensity * float(lanes * 2) + 0.5f);
        int onIt = 0;
        for (const auto& a : m_agents)
            onIt += a->fwRoute == int(ri) ? 1 : 0;
        for (int attempt = 0; attempt < (initial ? want * 3 : 2) && onIt < want && have < maxFreewayCars; ++attempt) {
            Random rng(hashOf(++m_rng, 4242, uint64_t(ri)));
            const int dir = rng.chance(0.5f) ? 1 : -1;
            const int lane = rng.range(0, lanes - 1);
            const float s = rng.range(sLo, sHi);
            glm::vec2 t;
            float deck = 0.0f;
            const glm::vec2 p = freewayLanePoint(w, int(ri), dir, lane, s, &t, &deck);
            const float dist = glm::length(p - c);
            if (dist > ghostRange - 20.0f || dist < (initial ? 45.0f : physicsRange + 70.0f))
                continue;
            bool clear = true;
            for (const auto& o : m_agents)
                if (glm::length(glm::vec2(o->position.x, o->position.z) - p) < 22.0f) {
                    clear = false;
                    break;
                }
            if (!clear)
                continue;
            // The cars already in that lane (or easing into it), by where they are along the route:
            // the one just ahead and the one just behind.
            const TrafficAgent* ahead = nullptr;
            const TrafficAgent* behind = nullptr;
            float gapAhead = 1e9f, gapBehind = 1e9f;
            for (const auto& o : m_agents) {
                if (o->fwRoute != int(ri) || o->fwDir != dir)
                    continue;
                // (Where it is across the road right now: its lane, less any shift still to ease off.)
                const float across = float(o->fwLane) - o->laneShift / std::max(laneWidth(r), 0.1f);
                if (o->fwLane != lane && std::abs(across - float(lane)) > 0.9f)
                    continue;
                const float along = (o->fwS - s) * float(dir);
                if (along >= 0.0f && along < gapAhead) {
                    gapAhead = along;
                    ahead = o.get();
                } else if (along < 0.0f && -along < gapBehind) {
                    gapBehind = -along;
                    behind = o.get();
                }
            }
            if (ahead)
                gapAhead -= ahead->halfLength + 2.6f; // (bumper to bumper, with a typical car's half length for this one)
            if (behind)
                gapBehind -= behind->halfLength + 2.6f;
            if (gapAhead < 8.0f || gapBehind < 8.0f)
                continue;
            auto agent = std::make_unique<TrafficAgent>();
            TrafficAgent& a = *agent;
            a.id = m_nextId++;
            a.driverSeed = rng.next();
            // Who's on an expressway: everyday cars, and in the right lane the odd work truck (a
            // dump truck, a mixer, a utility or mail truck). Never a police car, ambulance, fire
            // engine or army truck going about no business, and never a trailer on its own (no
            // engine: semis come as whole rigs).
            {
                const auto& catalogue = carCatalogue();
                auto everyday = [&](size_t i) { return i < catalogue.size() && catalogue[i].livery == Livery::None; };
                auto workTruck = [&](size_t i) {
                    if (i >= catalogue.size())
                        return false;
                    const Livery l = catalogue[i].livery;
                    return l == Livery::DumpTruck || l == Livery::Mixer || l == Livery::Utility || l == Livery::Mail;
                };
                Random pick(hashOf(a.driverSeed, 3));
                a.model = 0;
                for (int tries = 0; tries < 24; ++tries) {
                    const size_t m = size_t(pick.next() % uint32_t(m_models.size()));
                    const bool big = m_models[m].halfExtents.z >= 3.4f;
                    if ((everyday(m) && (!big || lane == 0)) || (lane == 0 && workTruck(m) && pick.chance(0.35f))) {
                        a.model = int(m);
                        break;
                    }
                }
            }
            a.paint = rng.next();
            a.fwRoute = int(ri);
            a.fwDir = dir;
            a.fwLane = lane;
            a.fwS = s;
            a.road = RoadKind::Country; // (unused on a freeway: the route has its own speeds)
            const CarModelData& md = m_models[size_t(a.model)];
            a.halfLength = md.halfExtents.z;
            a.halfWidth = md.halfExtents.x;
            const bool truck = a.halfLength > 3.4f;
            // Who's driving: their own speed (some well over, a few under), gap and manners.
            const float limit = limitOf(r) * (r.spec.kind == RouteKind::Highway ? 0.95f : 1.0f);
            a.idm = truck ? ai::idmTruck(limit) : ai::idmFreeway(limit * rng.range(0.9f, 1.14f));
            a.idm.timeGap *= rng.range(0.8f, 1.3f);
            a.mobil.politeness = rng.range(0.05f, 0.6f);
            a.mobil.threshold = rng.range(0.25f, 0.7f); // how much quicker the other lane must be to bother
            a.laneHold = rng.range(6.0f, 14.0f);        // settles into a lane for a while after a change
            a.speedFactor = a.idm.desiredSpeed / std::max(limit, 1.0f);
            a.position = a.previousPosition = {p.x, deck, p.y};
            a.yaw = a.previousYaw = yawOf(t);
            a.speed = a.idm.desiredSpeed * rng.range(0.75f, 1.0f);
            // Not faster than it could follow whoever's ahead (a jam ahead: it arrives slow, in the
            // queue, not at seventy into the back of it), and not so slow the car behind must stand
            // on its brakes.
            if (ahead) {
                const float lead = ahead->speed;
                while (a.speed > lead && ai::idmDesiredGap(a.idm, a.speed, a.speed - lead) > gapAhead)
                    a.speed = std::max(lead, a.speed - 1.0f);
                if (ai::idmDesiredGap(a.idm, a.speed, a.speed - lead) > gapAhead * 1.5f)
                    continue;
            }
            if (behind && ai::idmAccel(behind->idm, behind->speed, gapBehind, a.speed) < -3.0f)
                continue;
            a.laneCooldown = rng.range(1.0f, 4.0f);
            // A path so the rest of the traffic code (and anything that asks where a car is going) has one.
            a.path = {p, p + t * 30.0f};
            a.pathS = {0.0f, 30.0f};
            m_agents.push_back(std::move(agent));
            ++onIt;
            ++have;
        }
    }
}

void TrafficSystem::driveFreeway(const World& w, TrafficAgent& a, float dt)
{
    a.previousPosition = a.position;
    a.previousYaw = a.yaw;
    a.modeTime += dt;
    const Route& r = w.roads().routes()[size_t(a.fwRoute)];
    const int lanes = lanesOf(r);
    const float laneW = laneWidth(r);

    // Where it is now.
    glm::vec2 pos{a.position.x, a.position.z};
    float speed = a.speed;
    if (a.car) {
        const VehicleState& vs = a.car->vehicle->state();
        a.position = vs.position;
        pos = {vs.position.x, vs.position.z};
        const glm::vec3 f3 = vs.rotation * glm::vec3(0, 0, 1);
        if (glm::length(glm::vec2(f3.x, f3.z)) > 0.1f)
            a.yaw = yawOf(glm::normalize(glm::vec2(f3.x, f3.z)));
        speed = vs.forwardSpeed;
        a.speed = std::max(0.0f, speed);
        // Keep fwS on the car: slide it along the lane to where the car is.
        for (int k = 0; k < 2; ++k) {
            glm::vec2 t;
            const glm::vec2 lp = freewayLanePoint(w, a.fwRoute, a.fwDir, a.fwLane, a.fwS, &t);
            a.fwS += float(a.fwDir) * glm::dot(pos - lp, t);
        }
        if (a.car->damage > a.lastDamage + 0.02f && a.mode == TrafficAgent::Mode::Driving) {
            a.mode = TrafficAgent::Mode::Crashed; // hit: stop where it is, hazards on
            a.modeTime = 0.0f;
            ++m_stats.crashes;
            if (std::getenv("FREEWAY_DEBUG")) {
                const glm::vec2 cen = pos;
                float dk = 0.0f;
                freewayLanePoint(w, a.fwRoute, a.fwDir, a.fwLane, a.fwS, nullptr, &dk);
                std::printf("[freeway] crash: %s (kind %d) at %.0f %.1f %.0f deck %.1f ground %.1f speed %.1f, player %.0f m away\n", r.spec.name.c_str(),
                            int(r.spec.kind), double(a.position.x), double(a.position.y), double(a.position.z), double(dk),
                            double(w.groundHeight(cen)), double(speed), double(glm::length(cen - glm::vec2(m_centre.x, m_centre.z))));
                float nd = 1e9f;
                const TrafficObstacle* hit = nullptr;
                for (const TrafficObstacle& o : m_obstacles)
                    if (o.carId != a.car->id && glm::length(o.position - cen) < nd) {
                        nd = glm::length(o.position - cen);
                        hit = &o;
                    }
                if (hit) {
                    int route = -2, model = -1;
                    for (const auto& b : m_agents)
                        if ((b->car && b->car->id == hit->carId) || (0x80000000u | b->id) == hit->carId) {
                            route = b->fwRoute;
                            model = b->model;
                        }
                    std::printf("    models: mine %d (half %.1f x %.1f, centre z %.2f), theirs %d (obstacle half %.1f x %.1f)\n", a.model,
                                double(a.halfLength), double(a.halfWidth), double(m_models[size_t(a.model)].center.z), model,
                                double(hit->halfLength), double(hit->halfWidth));
                    std::printf("    nearest: id %x %.1f m, y %.1f, route %d, player %d, fwd %.2f %.2f vs mine %.2f %.2f\n", hit->carId, double(nd),
                                double(hit->y), route, int(hit->player), double(hit->forward.x), double(hit->forward.y),
                                double(std::sin(a.yaw)), double(std::cos(a.yaw)));
                }
            }
        }
        a.lastDamage = a.car->damage;
    }
    glm::vec2 t;
    float deck = 0.0f;
    const glm::vec2 laneCentre = freewayLanePoint(w, a.fwRoute, a.fwDir, a.fwLane, a.fwS, &t, &deck);
    const glm::vec2 right = rightOf(t);
    const uint32_t ghostId = 0x80000000u | a.id;
    const uint32_t selfId = a.car ? a.car->id : ghostId;

    // Who's ahead and behind, in any lane, by where they sit across the road.
    // (Every car and person is in m_obstacles: other freeway cars, the player,
    // street traffic on a highway, someone who has wandered onto the road.)
    struct Neighbour {
        float gap = 1e9f;    // bumper to bumper
        float speed = 0.0f;  // along our way
        bool found = false;
        bool sameWay = false;  // another freeway car going our way (not someone crossing or on foot)
        float idmFollower = 0.0f; // (followers) their IDM acceleration toward what's ahead of them now
    };
    // (Sizing up a lane to move into, anyone with any of their car in it counts: someone else
    // easing into the same lane from the far side, a car straddling the line.)
    auto scan = [&](int laneDelta, Neighbour& lead, Neighbour& follow, float bodyShare = 0.6f) {
        // The lateral centre of that lane, relative to where this car's lane centre is (metres right).
        const float laneAt = -float(laneDelta) * laneW;
        for (const TrafficObstacle& o : m_obstacles) {
            if (o.carId == selfId || o.carId == ghostId || (a.formerCarId && o.carId == a.formerCarId))
                continue; // itself (as a ghost too: the list was made before it became a physics car)
            // Street traffic and people on a slab over a sunk stretch, or under a viaduct, are on
            // another level: not in the way.
            if (o.y != kObstacleNoHeight && std::abs(o.y - deck) > 3.0f)
                continue;
            glm::vec2 rel = o.position - laneCentre;
            const float along = glm::dot(rel, t);
            if (along > 160.0f || along < -90.0f)
                continue;
            float lateral = glm::dot(rel, right);
            // Someone crossing (a street car at a level crossing, a person running across):
            // where they'll be when we get there, if that's in this lane.
            if (!o.freeway && along > 0.0f && std::abs(glm::dot(o.velocity, right)) > 1.0f) {
                const float when = std::min(along / std::max(speed, 3.0f), 5.0f);
                const float later = glm::dot(o.position + o.velocity * when - laneCentre, right);
                if (std::abs(later - laneAt) < std::abs(lateral - laneAt))
                    lateral = later;
            }
            const float half = std::abs(glm::dot(o.forward, t)) * o.halfWidth + std::abs(glm::dot(o.forward, right)) * o.halfLength;
            if (std::abs(lateral - laneAt) > laneW * 0.5f + half * bodyShare)
                continue;
            const float halfAlong = std::abs(glm::dot(o.forward, t)) * o.halfLength + std::abs(glm::dot(o.forward, right)) * o.halfWidth;
            const float v = glm::dot(o.velocity, t);
            if (along >= 0.0f) {
                const float gap = along - a.halfLength - halfAlong;
                if (gap < lead.gap) {
                    lead.gap = gap;
                    lead.speed = v;
                    lead.found = true;
                    lead.sameWay = o.freeway && glm::dot(o.forward, t) > 0.7f;
                }
            } else {
                const float gap = -along - a.halfLength - halfAlong;
                if (gap < follow.gap) {
                    follow.gap = gap;
                    follow.speed = v;
                    follow.found = true;
                }
            }
        }
    };
    Neighbour lead, follow;
    scan(0, lead, follow);
    // Mid lane change, also mind the lane we're leaving.
    if (std::abs(a.laneShift) > laneW * 0.3f) {
        Neighbour l2, f2;
        scan(a.laneShift > 0.0f ? -1 : 1, l2, f2);
        if (l2.found && l2.gap < lead.gap)
            lead = l2;
    }
    const float accelNow = ai::idmAccel(a.idm, speed, lead.found ? lead.gap : 1e9f, lead.speed);
    // (Tailgating is about the car ahead in the same flow: a street car over a level
    // crossing or someone on foot is a different hazard, counted as crashes if it comes to that.)
    if (lead.found && lead.sameWay && speed > 3.0f)
        m_fwStats.minGap = std::min(m_fwStats.minGap, lead.gap);

    // Lane change? MOBIL, a couple of times a second at most, not mid-change.
    a.laneCooldown -= dt;
    if (a.mode == TrafficAgent::Mode::Driving && a.laneCooldown <= 0.0f && std::abs(a.laneShift) < 0.3f && lanes > 1) {
        a.laneCooldown = 0.7f;
        float best = 0.0f;
        int bestDelta = 0;
        for (int delta : {-1, 1}) {
            const int to = a.fwLane + delta;
            if (to < 0 || to >= lanes)
                continue;
            Neighbour nl, nf;
            scan(delta, nl, nf, 1.15f);
            ai::LaneChangeView v;
            v.toRight = delta < 0;
            v.meNow = accelNow;
            v.meAfter = ai::idmAccel(a.idm, speed, nl.found ? nl.gap : 1e9f, nl.speed);
            if (nf.found) {
                // The new follower: now it follows the new leader; after, it follows me.
                const ai::IdmParams them = ai::idmFreeway(a.idm.desiredSpeed);
                const float toLeadNow = nl.found ? nf.gap + 2.0f * a.halfLength + nl.gap : 1e9f;
                v.newFollowerNow = ai::idmAccel(them, nf.speed, toLeadNow, nl.speed);
                v.newFollowerAfter = ai::idmAccel(them, nf.speed, nf.gap, speed);
            }
            if (follow.found) {
                const ai::IdmParams them = ai::idmFreeway(a.idm.desiredSpeed);
                v.oldFollowerNow = ai::idmAccel(them, follow.speed, follow.gap, speed);
                v.oldFollowerAfter = ai::idmAccel(them, follow.speed, lead.found ? follow.gap + 2.0f * a.halfLength + lead.gap : 1e9f, lead.speed);
            }
            // Nobody cuts in with someone alongside.
            if (nf.found && nf.gap < 2.0f)
                continue;
            if (nl.found && nl.gap < 3.0f)
                continue;
            // Nor pulls out right behind someone much slower (it would have to stand on the brakes).
            if (v.meAfter < -3.0f)
                continue;
            const float inc = ai::mobilIncentive(a.mobil, v);
            if (inc > best) {
                best = inc;
                bestDelta = delta;
            }
        }
        if (bestDelta != 0) {
            a.fwLane += bestDelta;
            a.laneShift += float(bestDelta) * laneW; // still where it was: ease across
            a.laneCooldown = a.laneHold;
            ++a.laneChanges;
            ++m_fwStats.laneChanges;
        }
    }
    // Across into the new lane over about three seconds (quicker at low speed).
    if (a.laneShift != 0.0f) {
        const float rate = laneW / 3.0f;
        const float step = std::min(std::abs(a.laneShift), rate * dt);
        a.laneShift -= std::copysign(step, a.laneShift);
    }

    // Speed: IDM, held on a crash.
    float accel = accelNow;
    if (a.mode != TrafficAgent::Mode::Driving)
        accel = -6.0f;
    a.braking = accel < -0.5f;

    if (!a.car) {
        a.speed = std::max(0.0f, a.speed + accel * dt);
        a.fwS += float(a.fwDir) * a.speed * dt;
        glm::vec2 t2;
        float deck2 = 0.0f;
        glm::vec2 p = freewayLanePoint(w, a.fwRoute, a.fwDir, a.fwLane, a.fwS, &t2, &deck2);
        p += rightOf(t2) * a.laneShift; // (a statement of its own: t2 is only set by the call)
        a.position = {p.x, deck2, p.y};
        // Heading: along the lane, turned a touch toward the lane it's easing into.
        glm::vec2 face = t2;
        if (a.laneShift != 0.0f && a.speed > 1.0f)
            face = glm::normalize(t2 - rightOf(t2) * std::copysign(laneW / 3.0f / a.speed, a.laneShift));
        a.yaw = yawOf(face);
        a.path = {p, p + t2 * 30.0f};
        a.pathS = {0.0f, 30.0f};
        return;
    }

    // A physics car: pedals for the IDM speed, pure pursuit on the lane.
    DriverInput& in = a.car->aiInput;
    in = {};
    const float want = std::max(0.0f, speed + accel * 0.8f);
    const float err = want - speed;
    if (a.mode != TrafficAgent::Mode::Driving || (want < 0.25f && speed < 1.2f)) {
        in.handbrake = speed < 1.2f;
        in.brake = speed >= 1.2f ? 0.8f : 0.0f;
    } else if (err > 0.0f) {
        in.throttle = std::clamp(err * 0.35f + 0.15f, 0.0f, 1.0f);
    } else if (err < -0.3f && speed > 1.0f) {
        in.brake = std::clamp(-accel / 9.0f + 0.05f, 0.05f, 1.0f);
    }
    const float look = ai::lookAheadFor(speed, 0.55f, 6.0f, 40.0f);
    glm::vec2 ta;
    glm::vec2 aim = freewayLanePoint(w, a.fwRoute, a.fwDir, a.fwLane, a.fwS + float(a.fwDir) * look, &ta);
    aim += rightOf(ta) * a.laneShift; // (after the call: it sets ta)
    const glm::vec3 local = glm::inverse(a.car->current.rotation) * glm::vec3(aim.x - pos.x, 0.0f, aim.y - pos.y);
    const float alpha = std::atan2(local.x, std::max(local.z, 0.1f)); // + = to the car's left
    const VehicleSettings& vs = a.car->vehicle->settings();
    const float angle = ai::purePursuit(alpha, vs.wheelbase, look);
    const float maxSteer = vs.maxSteerDegrees * 3.14159265f / 180.0f;
    in.steer = std::clamp(-angle / maxSteer * (1.0f + std::abs(speed) / 28.0f), -1.0f, 1.0f);
    a.path = {aim, aim + ta * 30.0f};
    a.pathS = {0.0f, 30.0f};
}

} // namespace sandbox
