// Yellow school buses (city/CityServices.h).
//
// Modelled on a big city's contracted school bus routes and the Illinois rules
// for them: on school days a Type C bus runs its morning pick-ups (about 6:30
// to 8:30) and afternoon drop-offs (about 2:15 to 4:15), a handful of stops at
// corners of the house blocks. Coming up to a stop the driver turns on the
// amber 8-way lights; stopped, the door opens, the red lights flash and the stop
// arm swings out from the driver's side. Every car behind it must stop and wait
// until the arm folds away (Illinois 625 ILCS 5/11-1414); on a road with two
// lanes each way, traffic coming the other way doesn't have to. Drivers here
// wait in both lanes behind the bus; anyone on lights and siren still goes
// round. Children are never shown: they're aboard or meet the bus out of sight.
//
// Shut down: the schools closed (schools/ShutSchools.h), so schoolBusHours() is never true.

#include "CityServices.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

constexpr uint32_t kCityUnitBase = 0x20000000u; // as CityServices.cpp
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

constexpr float kAmFrom = 6.5f, kAmTo = 8.5f, kPmFrom = 14.25f, kPmTo = 16.25f;
constexpr float kArmTime = 1.5f;  // the arm swinging out (or back)
constexpr float kDwell = 14.0f;   // door open: children on or off
constexpr int kStopsPerRun = 3;   // stops acted out near the player

} // namespace

bool CityServices::schoolBusHours() const
{
    // No bus runs any more: Redline has no children, and the city's schools are shut for good
    // (schools/ShutSchools.h). The buses rust in the scrapyards. The runs below are kept for the
    // record (and the bus model for the showroom); no hour of any day is a bus hour now.
    (void)kAmFrom;
    (void)kAmTo;
    (void)kPmFrom;
    (void)kPmTo;
    return false;
}

void CityServices::busDirector(const World& w, const CityInput& in, TrafficSystem& traffic)
{
    const int run = dayIndex(m_clock) * 2 + (m_hour >= 12.0f ? 1 : 0);
    if (run != m_busRun) {
        m_busRun = run;
        m_busServed.clear();
    }
    m_busCooldown -= 1.0f; // (once a second)
    if (!schoolBusHours() || crewsOut(CrewKind::SchoolBus) > 0 || m_busCooldown > 0.0f)
        return;
    if (sendSchoolBus(w, traffic, flat(in.player)))
        m_busCooldown = 240.0f; // (the next bus a few minutes on)
    else
        m_busCooldown = 60.0f;
}

bool CityServices::sendSchoolBus(const World& w, TrafficSystem& traffic, glm::vec2 nearTo)
{
    // A stop at the far corner of each of the nearest house blocks it hasn't stopped at this run.
    std::vector<std::pair<float, std::pair<glm::vec2, glm::vec2>>> found;
    const int cbx = w.blockX(nearTo.x), cbz = w.blockZ(nearTo.y);
    for (int dz = -3; dz <= 3; ++dz)
        for (int dx = -3; dx <= 3; ++dx) {
            const int bx = cbx + dx, bz = cbz + dz;
            if (!cityPickup(w, bx, bz) || m_busServed.count(blockKey(bx, bz)))
                continue;
            // Its longest street side.
            int bestSide = -1;
            float bestLen = 0.0f;
            for (int side = 0; side < 4; ++side) {
                const FaceGeometry g = faceGeometry(w, {bx, bz, side});
                if (g.street && g.length() > bestLen) {
                    bestLen = g.length();
                    bestSide = side;
                }
            }
            if (bestSide < 0 || bestLen < 30.0f)
                continue;
            const FaceGeometry g = faceGeometry(w, {bx, bz, bestSide});
            const glm::vec2 at = g.lane(bestLen - 12.0f);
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
    for (const auto& s : stops)
        m_busServed.insert(blockKey(w.blockX(s.first.x - s.second.y * 6.0f), w.blockZ(s.first.y + s.second.x * 6.0f)));
    return startBus(w, traffic, stops);
}

bool CityServices::startBus(const World& w, TrafficSystem& traffic, const std::vector<std::pair<glm::vec2, glm::vec2>>& stops)
{
    if (m_busModel < 0 || stops.empty())
        return false;
    Crew& c = newCrew(CrewKind::SchoolBus);
    for (const auto& s : stops) {
        c.busStops.push_back(s.first);
        c.busFacing.push_back(s.second);
    }
    // In from well back along the first stop's street.
    const glm::vec2 first = c.busStops.front();
    const glm::vec2 from = first - c.busFacing.front() * 170.0f;
    TrafficAgent* a = traffic.spawnService(w, m_busModel, 0, from, first, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    a->orders.speedCap = 11.0f;
    a->orders.pullOver = 0.6f;
    a->orders.stopShort = 0.0f;
    traffic.setDestination(w, *a, first, true);
    std::printf("[city] school bus %u: %zu stops this run\n", c.id, c.busStops.size());
    return true;
}

void CityServices::stepBus(const World& w, Crew& c, TrafficSystem& traffic, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    auto armIn = [&]() {
        c.stopArm = std::max(0.0f, c.stopArm - dt / kArmTime);
        if (c.stopArm <= 0.0f) {
            c.reds = false;
            a->stopArm = false;
        }
    };
    if (c.phase == Crew::Phase::Leaving) {
        armIn();
        c.ambers = false;
        a->hold = false;
        a->orders.active = false;
        return;
    }
    if (c.busAt >= c.busStops.size()) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    const glm::vec2 stop = c.busStops[c.busAt];
    const float toStop = glm::length(flat(a->position) - stop);
    if (c.phase == Crew::Phase::Driving) {
        c.phaseTime += dt;
        c.ambers = toStop < 60.0f; // the ambers come on a good way out
        armIn();
        const bool stuck = c.phaseTime > 90.0f && a->speed < 0.5f && toStop < 40.0f;
        if (!a->arrived && !stuck) {
            if (c.phaseTime > 240.0f) {
                std::printf("[city] school bus %u: couldn't get to stop %zu, skipped it\n", c.id, c.busAt);
                // What held it up (for a CI run that goes this way: PR 319's Linux runs did, never locally).
                std::printf("[city]   bus at %.1f %.1f, %.1f m from the stop at %.1f %.1f, speed %.2f m/s, s %.1f of %.1f m on its path,"
                            " lane %d %d, dead end %d, held %d, blocked %.1f s, wedged %.1f s, orders %d to %.1f %.1f\n",
                            double(a->position.x), double(a->position.z), double(toStop), double(stop.x), double(stop.y), double(a->speed),
                            double(a->s), double(a->pathS.empty() ? 0.0f : a->pathS.back()), a->lx, a->lz, int(a->deadEnd), int(a->hold),
                            double(a->blockedTime), double(a->wedgedTime), int(a->orders.active), double(a->orders.destination.x),
                            double(a->orders.destination.y));
                {
                    // The nearest vehicles, and whether they're moving.
                    std::vector<std::pair<float, const TrafficAgent*>> near;
                    for (const auto& o : traffic.agents())
                        if (o.get() != a)
                            near.push_back({glm::length(flat(o->position) - flat(a->position)), o.get()});
                    std::sort(near.begin(), near.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
                    for (size_t i = 0; i < near.size() && i < 4 && near[i].first < 60.0f; ++i)
                        std::printf("[city]   vehicle %u (model %d) %.1f m away at %.1f %.1f, speed %.2f, held %d, blocked %.1f s\n", near[i].second->id,
                                    near[i].second->model, double(near[i].first), double(near[i].second->position.x), double(near[i].second->position.z),
                                    double(near[i].second->speed), int(near[i].second->hold), double(near[i].second->blockedTime));
                }
                ++c.busAt;
                c.phaseTime = 0.0f;
                if (c.busAt < c.busStops.size())
                    traffic.setDestination(w, *a, c.busStops[c.busAt], true);
            }
            return;
        }
        if (stuck)
            std::printf("[city] school bus %u: held up short of stop %zu, stopping where it is\n", c.id, c.busAt);
        a->hold = true;
        a->stopArm = true;
        c.phase = Crew::Phase::Working;
        c.phaseTime = 0.0f;
        c.ambers = false;
        c.reds = true;
        ++m_busDoors;
        return;
    }
    // Stopped: the arm out, the reds flashing, the door open; then the arm folds and it goes on.
    c.phaseTime += dt;
    const glm::vec2 f = forwardOf(a->yaw), left{f.y, -f.x}; // (+X is a vehicle's left)
    // Traffic in the lane beside it waits too (the bus itself holds up its own lane).
    WorkZone z;
    z.centre = flat(a->position) + left * 3.5f;
    z.forward = f;
    z.halfLength = a->halfLength + 0.5f;
    z.halfWidth = 1.5f;
    z.stop = true;
    if (c.phaseTime < kDwell + kArmTime) {
        c.stopArm = std::min(1.0f, c.stopArm + dt / kArmTime);
        m_workZones.push_back(z);
        a->stopArm = true;
        return;
    }
    // Door shut, arm in: the reds go off with it, then away.
    armIn();
    if (c.stopArm > 0.0f) {
        m_workZones.push_back(z);
        return;
    }
    ++m_busStops;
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
