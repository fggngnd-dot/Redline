// The city's transit buses (city/CityServices.h).
//
// Modelled on a big city's bus routes: from early morning to after midnight a 40 ft low-floor bus works its
// way along the streets, pulling in to the kerb at a stop every block or two. Stopped, it kneels (the front kerb
// side lets down about 10 cm on its air bag so the step is low), both doors fold open, people get on and off,
// and now and then the driver flips the ramp out of the front door for a wheelchair or a stroller; then the doors
// close, it rises and pulls away. (Riders aren't acted out yet: the bus does its part at each stop.)

#include "CityServices.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

constexpr float kFrom = 5.0f, kTo = 25.0f; // 5 am to 1 am
constexpr int kStopsPerRun = 4;            // stops acted out near the player
constexpr float kKneel = 1.6f;             // letting the front down (or back up)
constexpr float kDoors = 1.4f;             // the doors folding open (or shut)
constexpr float kDwell = 12.0f;            // doors open: riders on and off
constexpr float kRamp = 4.0f;              // the ramp flipping out (or back in)
constexpr float kRampDwell = 22.0f;        // ... and a chair rolling on

float approach(float v, float to, float step) { return v + std::clamp(to - v, -step, step); }

} // namespace

bool CityServices::transitHours() const
{
    return m_hour >= kFrom || m_hour < kTo - 24.0f;
}

void CityServices::transitDirector(const World& w, const CityInput& in, TrafficSystem& traffic)
{
    m_transitCooldown -= 1.0f; // (once a second)
    if (m_transitModel < 0 || !transitHours() || crewsOut(CrewKind::Transit) > 0 || m_transitCooldown > 0.0f)
        return;
    m_transitCooldown = sendTransitBus(w, traffic, flat(in.player)) ? 150.0f : 45.0f;
}

bool CityServices::sendTransitBus(const World& w, TrafficSystem& traffic, glm::vec2 nearTo)
{
    // A stop near the far end of the longest street side of each of the nearest blocks (houses, shops or
    // offices alike), the nearest few in turn.
    std::vector<std::pair<float, std::pair<glm::vec2, glm::vec2>>> found;
    const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx) {
            const int bx = cbx + dx, bz = cbz + dz;
            int bestSide = -1;
            float bestLen = 0.0f;
            for (int side = 0; side < 4; ++side) {
                const FaceGeometry g = faceGeometry(w, {bx, bz, side});
                if (g.street && g.length() > bestLen) {
                    bestLen = g.length();
                    bestSide = side;
                }
            }
            if (bestSide < 0 || bestLen < 40.0f)
                continue;
            const FaceGeometry g = faceGeometry(w, {bx, bz, bestSide});
            const glm::vec2 at = g.lane(bestLen - 15.0f);
            found.push_back({glm::length(at - nearTo), {at, g.drive}});
        }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::pair<glm::vec2, glm::vec2>> stops;
    for (const auto& f : found) {
        if (f.first > noticeRange)
            break;
        stops.push_back(f.second);
        if (int(stops.size()) >= kStopsPerRun)
            break;
    }
    if (stops.empty())
        return false;
    Crew& c = newCrew(CrewKind::Transit);
    for (const auto& s : stops) {
        c.busStops.push_back(s.first);
        c.busFacing.push_back(s.second);
    }
    const glm::vec2 first = c.busStops.front();
    const glm::vec2 from = first - c.busFacing.front() * 170.0f;
    TrafficAgent* a = traffic.spawnService(w, m_transitModel, 0, from, first, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    a->orders.speedCap = 12.5f; // (about 28 mph on the city's streets)
    a->orders.pullOver = 0.6f;
    a->orders.stopShort = 0.0f;
    traffic.setDestination(w, *a, first, true);
    std::printf("[city] transit bus %u: %zu stops this run\n", c.id, c.busStops.size());
    return true;
}

void CityServices::stepTransit(const World& w, Crew& c, TrafficSystem& traffic, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Leaving) {
        c.doors = approach(c.doors, 0.0f, dt / kDoors);
        c.busRamp = approach(c.busRamp, 0.0f, dt / kRamp);
        if (c.doors <= 0.0f)
            c.kneel = approach(c.kneel, 0.0f, dt / kKneel);
        a->hold = c.kneel > 0.0f; // (it shuts up and rises before it goes)
        a->orders.active = false;
        return;
    }
    if (c.busAt >= c.busStops.size()) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        const float toStop = glm::length(flat(a->position) - c.busStops[c.busAt]);
        const bool stuck = c.phaseTime > 90.0f && a->speed < 0.5f && toStop < 40.0f;
        // Not getting anywhere: say why in the log, once a minute (a bus that skipped every stop on one CI
        // machine and on no other).
        if (!a->arrived && !stuck && a->speed < 0.5f && c.phaseTime > 60.0f && std::fmod(c.phaseTime, 60.0f) < dt) {
            std::printf("[city] transit bus %u held up %.0f s, %.0f m from stop %zu: at %.1f %.1f yaw %.2f, %s%s, mode %d, path %zu s %.1f, "
                        "blocked %.0f s, lost %.0f s, overtake %.1f, back-up %.1f, waits on %d (car %x)\n",
                        c.id, double(c.phaseTime), double(toStop), c.busAt, double(a->position.x), double(a->position.z), double(a->yaw),
                        a->car ? "a car" : "a ghost", a->hold ? ", held" : "", int(a->mode), a->path.size(), double(a->s),
                        double(a->blockedTime), double(a->lostTime), double(a->overtake), double(a->backUp), a->waitWhy, a->waitOn);
            const glm::vec2 fwd(std::sin(a->yaw), std::cos(a->yaw));
            for (const auto& o : traffic.agents()) {
                if (o.get() == a)
                    continue;
                const glm::vec2 d = flat(o->position) - flat(a->position);
                const float ahead = glm::dot(d, fwd), side = glm::dot(d, glm::vec2(fwd.y, -fwd.x));
                if (ahead > -2.0f && ahead < 25.0f && std::abs(side) < 4.0f)
                    std::printf("[city]   in front: agent %u (car %x) model %d, %.1f m ahead %.1f aside, yaw %.2f, speed %.1f, mode %d%s%s%s, unit %u, "
                                "overtake %.1f, waits on %d (car %x)\n", o->id, o->car ? o->car->id : (0x80000000u | o->id), o->model, double(ahead), double(side), double(o->yaw),
                                double(o->speed), int(o->mode), o->hold ? ", held" : "", o->car ? ", a car" : ", a ghost",
                                o->arrived ? ", arrived" : "", o->unit, double(o->overtake), o->waitWhy, o->waitOn);
            }
        }
        if (!a->arrived && !stuck) {
            if (c.phaseTime > 240.0f) {
                std::printf("[city] transit bus %u: couldn't get to stop %zu, skipped it\n", c.id, c.busAt);
                ++c.busAt;
                c.phaseTime = 0.0f;
                if (c.busAt < c.busStops.size())
                    traffic.setDestination(w, *a, c.busStops[c.busAt], true);
            }
            return;
        }
        a->hold = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        // Every sixth stop or so someone needs the ramp.
        c.rampHere = ((c.id * 7u + uint32_t(c.busAt) * 13u) % 6u) == 0u;
        return;
    }
    // Stopped: kneel, doors open, dwell (the ramp out and in for a chair), doors shut, up, away.
    c.phaseTime += dt;
    a->hold = true;
    const float dwell = c.rampHere ? kRampDwell : kDwell;
    const float open = kKneel, shut = kKneel + kDoors + dwell;
    if (c.phaseTime < shut) {
        c.kneel = approach(c.kneel, 1.0f, dt / kKneel);
        if (c.phaseTime > open)
            c.doors = approach(c.doors, 1.0f, dt / kDoors);
        const bool rampOut = c.rampHere && c.phaseTime > open + kDoors && c.phaseTime < shut - kRamp;
        c.busRamp = approach(c.busRamp, rampOut ? 1.0f : 0.0f, dt / kRamp);
        return;
    }
    c.busRamp = approach(c.busRamp, 0.0f, dt / kRamp);
    if (c.busRamp <= 0.0f)
        c.doors = approach(c.doors, 0.0f, dt / kDoors);
    if (c.doors <= 0.0f)
        c.kneel = approach(c.kneel, 0.0f, dt / kKneel);
    if (c.kneel > 0.0f || c.doors > 0.0f)
        return;
    ++m_transitStops;
    a->hold = false;
    ++c.busAt;
    c.phaseTime = 0.0f;
    if (c.busAt >= c.busStops.size()) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phase = Crew::Phase::Driving;
    traffic.setDestination(w, *a, c.busStops[c.busAt], true);
}

} // namespace sandbox::city
