#include "Traffic.h"
#include "weather/RoadGrip.h"

#include <queue>
#include <cstdio>
#include <cstdlib>
#include "Random.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {
constexpr float kClearOverhead = 2.0f; // m under a flying car: higher than this it's nothing to drive round

constexpr float kPi = 3.14159265f;
constexpr float kComfortBrake = 2.6f;   // m/s², easing up to a stop line
constexpr float kFirmBrake = 5.0f;      // m/s², for the car ahead
constexpr float kStopLineBack = 4.6f;   // the stop line is this far before the junction's edge
constexpr float kLookAhead = 48.0f;     // how far ahead drivers watch the road

// How common each model is in traffic (same order as the catalogue).
int pickTrafficModel(Random& rng)
{
    static const float weights[] = {5.0f, 4.0f, 1.8f, 3.4f, 2.4f, 0.5f, 1.4f, 1.1f};
    const size_t n = std::min(carCatalogue().size(), sizeof(weights) / sizeof(weights[0]));
    float total = 0.0f;
    for (size_t i = 0; i < n; ++i)
        total += weights[i];
    float r = rng.range(0.0f, total);
    for (size_t i = 0; i < n; ++i) {
        if (r < weights[i])
            return int(i);
        r -= weights[i];
    }
    return 0;
}

float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

float wrapAngle(float a)
{
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

} // namespace

TrafficSystem::TrafficSystem(PhysicsWorld& physics, CarSystem& cars, const std::vector<CarModelData>& models)
    : m_physics(physics), m_cars(cars), m_models(models)
{
}

TrafficSystem::~TrafficSystem() { clear(); }

void TrafficSystem::clear()
{
    for (auto& a : m_agents)
        if (a->car)
            m_cars.remove(a->car);
    m_agents.clear();
    m_horns.clear();
    m_started = false;
}

std::vector<HornEvent> TrafficSystem::takeHorns()
{
    std::vector<HornEvent> out;
    out.swap(m_horns);
    return out;
}

TrafficAgent* TrafficSystem::agentFor(const Car* car)
{
    for (auto& a : m_agents)
        if (car && a->car == car)
            return a.get();
    return nullptr;
}

void TrafficSystem::release(const Car* car)
{
    for (size_t i = 0; i < m_agents.size(); ++i)
        if (car && m_agents[i]->car == car) {
            m_agents[i]->car->traffic = false;
            m_agents[i]->car->aiDriving = false;
            m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
            return;
        }
}

TrafficAgent* TrafficSystem::adopt(const World& w, Car& car)
{
    if (TrafficAgent* had = agentFor(&car))
        return had;
    auto agent = std::make_unique<TrafficAgent>();
    TrafficAgent& a = *agent;
    a.car = &car;
    a.chauffeur = true;
    a.model = car.model;
    a.paint = car.paintPick;
    a.driverSeed = uint32_t(hashOf(car.id, 5151));
    a.speedFactor = 0.9f; // (a careful driver: the people in the back are walking about)
    a.gap = 2.6f;
    const CarModelData& md = m_models[size_t(car.model)];
    a.halfLength = md.halfExtents.z;
    a.halfWidth = md.halfExtents.x;
    const glm::vec3 f = car.current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    a.position = a.previousPosition = car.current.position;
    a.yaw = a.previousYaw = std::atan2(f.x, f.z);
    a.speed = std::max(0.0f, car.vehicle->state().forwardSpeed);
    rejoin(w, a);
    if (a.path.empty())
        return nullptr;
    a.id = m_nextId++;
    car.traffic = true;
    car.aiDriving = true;
    m_agents.push_back(std::move(agent));
    return m_agents.back().get();
}

// ---- Routes -------------------------------------------------------------------

bool TrafficSystem::startRoute(const World& w, TrafficAgent& a, int lx, int lz, Heading h, uint32_t seed)
{
    const RoadKind kind = streets::roadFrom(w, lx, lz, h);
    if (kind == RoadKind::None)
        return false;
    a.lx = lx;
    a.lz = lz;
    a.heading = h;
    a.road = kind;
    // Pick the turn at the next junction: mostly straight on.
    int nx = lx, nz = lz;
    step(nx, nz, h);
    Random rng(hashOf(seed, 41, legacyBlock(nx), legacyBlock(nz)));
    const Heading options[3] = {h, turnRight(h), turnLeft(h)};
    const float weights[3] = {0.56f, 0.24f, 0.20f};
    float total = 0.0f;
    bool open[3];
    for (int i = 0; i < 3; ++i) {
        open[i] = streets::roadFrom(w, nx, nz, options[i]) != RoadKind::None;
        if (open[i])
            total += weights[i];
    }
    a.deadEnd = total <= 0.0f;
    a.next = h;
    if (a.orders.active) {
        // Sent somewhere: the turn that brings it closest.
        a.next = bestTurn(w, a, nx, nz, a.deadEnd);
    } else if (!a.deadEnd) {
        float r = rng.range(0.0f, total);
        for (int i = 0; i < 3; ++i) {
            if (!open[i])
                continue;
            a.next = options[i];
            if (r < weights[i])
                break;
            r -= weights[i];
        }
    }
    buildPath(w, a);
    return true;
}

void TrafficSystem::buildPath(const World& w, TrafficAgent& a)
{
    const float half = w.roadWidth() * 0.5f, lane = streets::laneOffset(w);
    const glm::vec2 d = headingDir(a.heading);
    const glm::vec2 off = rightOf(d) * lane;
    int bx = a.lx, bz = a.lz;
    step(bx, bz, a.heading);
    const glm::vec2 cA = streets::junctionCentre(w, a.lx, a.lz), cB = streets::junctionCentre(w, bx, bz);
    a.path.clear();
    a.path.push_back(cA + d * half + off);
    const glm::vec2 entry = cB - d * half + off;
    a.path.push_back(entry);
    if (!a.deadEnd) {
        const glm::vec2 d2 = headingDir(a.next);
        const glm::vec2 exit = cB + d2 * half + rightOf(d2) * lane;
        if (a.next == a.heading) {
            a.path.push_back(exit);
        } else {
            // A smooth curve through the junction (a quadratic Bézier with its
            // control point where the two lanes cross).
            const glm::vec2 corner = std::abs(d.x) > 0.5f ? glm::vec2(exit.x, entry.y) : glm::vec2(entry.x, exit.y);
            for (int i = 1; i <= 8; ++i) {
                const float t = float(i) / 8.0f;
                a.path.push_back((1 - t) * (1 - t) * entry + 2 * (1 - t) * t * corner + t * t * exit);
            }
        }
    }
    a.pathS.assign(a.path.size(), 0.0f);
    for (size_t i = 1; i < a.path.size(); ++i)
        a.pathS[i] = a.pathS[i - 1] + glm::length(a.path[i] - a.path[i - 1]);
}

Heading TrafficSystem::bestTurn(const World& w, const TrafficAgent& a, int nx, int nz, bool& deadEnd) const
{
    const Heading h = a.heading;
    const Heading options[3] = {h, turnRight(h), turnLeft(h)};
    float best = 1e30f;
    Heading pick = h;
    deadEnd = true;
    for (int i = 0; i < 3; ++i) {
        if (streets::roadFrom(w, nx, nz, options[i]) == RoadKind::None)
            continue;
        int fx = nx, fz = nz;
        step(fx, fz, options[i]);
        // Where that road leads (its far junction), and whether the destination is on it.
        const glm::vec2 a0 = streets::junctionCentre(w, nx, nz), a1 = streets::junctionCentre(w, fx, fz);
        const glm::vec2 e = a1 - a0;
        const float t = std::clamp(glm::dot(a.orders.destination - a0, e) / glm::dot(e, e), 0.0f, 1.0f);
        const float onRoad = glm::length(a.orders.destination - (a0 + e * t));
        const glm::vec2 rel = a.orders.destination - a1;
        float cost = std::abs(rel.x) + std::abs(rel.y); // city blocks still to drive
        if (a.route) {
            // A planned route: seconds still to drive taking this way out of the junction (in metres
            // at city speed, so it compares with the distance along this road below).
            const float t = a.route->at(nx, nz, options[i]);
            cost = t < 1e29f ? t * 12.5f : 1e20f;
        }
        if (onRoad < w.roadWidth())
            cost = std::min(cost, onRoad); // it's on this road
        if (i == 0)
            cost -= 2.0f; // straight on when it's a tie
        if (cost < best) {
            best = cost;
            pick = options[i];
            deadEnd = false;
        }
    }
    return pick;
}

namespace {
int junctionNear(const World& w, glm::vec2 p, int& lx, int& lz)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin() - glm::vec2(rw * 0.5f);
    lx = int(std::round(rel.x / pitch));
    lz = int(std::round(rel.y / pitch));
    // The nearest actual junction (a ring at a time).
    for (int ring = 0; ring <= 4; ++ring)
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring)
                    continue;
                if (streets::armCount(w, lx + dx, lz + dz) > 0) {
                    lx += dx;
                    lz += dz;
                    return ring;
                }
            }
    return -1;
}
} // namespace

std::shared_ptr<const RouteField> TrafficSystem::routeTo(const World& w, glm::vec2 destination)
{
    int tx = 0, tz = 0;
    if (junctionNear(w, destination, tx, tz) < 0)
        return nullptr;
    const int side = w.blocksPerSide() + 1;
    if (tx < 0 || tz < 0 || tx >= side || tz >= side)
        return nullptr;
    const int target = tx + tz * side;
    for (size_t i = 0; i < m_routes.size(); ++i)
        if (m_routes[i]->target == target && m_routes[i]->side == side) {
            auto r = m_routes[i];
            m_routes.erase(m_routes.begin() + std::ptrdiff_t(i));
            m_routes.insert(m_routes.begin(), r);
            return r;
        }
    auto field = std::make_shared<RouteField>();
    field->target = target;
    field->side = side;
    field->seconds.assign(size_t(side) * size_t(side) * 4, 1e30f);
    // Dijkstra backward from the target over (junction, way out) states: leaving
    // junction j along h reaches n = j + h, where the driver goes straight on or
    // turns left or right (never back).
    using Item = std::pair<float, int>; // seconds, state = junction * 4 + heading
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const float pitch = w.pitch();
    auto edge = [&](int x, int z, Heading h) {
        const RoadKind kind = streets::roadFrom(w, x, z, h);
        return kind == RoadKind::None ? -1.0f : pitch / streets::speedLimit(kind);
    };
    // Any road that ends at the target.
    for (Heading h : {Heading::PosX, Heading::NegX, Heading::PosZ, Heading::NegZ}) {
        int x = tx, z = tz;
        step(x, z, opposite(h)); // the junction one block back
        if (x < 0 || z < 0 || x >= side || z >= side)
            continue;
        const float t = edge(x, z, h);
        if (t < 0.0f)
            continue;
        const int st = (x + z * side) * 4 + int(h);
        if (t < field->seconds[size_t(st)]) {
            field->seconds[size_t(st)] = t;
            open.push({t, st});
        }
    }
    while (!open.empty()) {
        const auto [t, st] = open.top();
        open.pop();
        if (t > field->seconds[size_t(st)])
            continue;
        const int node = st / 4, x = node % side, z = node / side;
        const Heading out = Heading(st % 4);
        // Who could have arrived at (x, z) and then left along `out`: drivers heading
        // `out` (straight on), or heading the way that `out` is a right or left turn from.
        for (Heading in : {out, turnLeft(out), turnRight(out)}) {
            int px = x, pz = z;
            step(px, pz, opposite(in));
            if (px < 0 || pz < 0 || px >= side || pz >= side)
                continue;
            const float e = edge(px, pz, in);
            if (e < 0.0f)
                continue;
            const int ps = (px + pz * side) * 4 + int(in);
            const float nt = t + e;
            if (nt < field->seconds[size_t(ps)]) {
                field->seconds[size_t(ps)] = nt;
                open.push({nt, ps});
            }
        }
    }
    m_routes.insert(m_routes.begin(), field);
    if (m_routes.size() > 12)
        m_routes.pop_back();
    return field;
}

float TrafficSystem::driveTime(const World& w, glm::vec2 from, glm::vec2 to)
{
    const auto field = routeTo(w, to);
    int fx = 0, fz = 0;
    if (!field || junctionNear(w, from, fx, fz) < 0)
        return 1e30f;
    return field->at(fx, fz);
}

float TrafficSystem::driveTime(const World& w, const TrafficAgent& a, glm::vec2 to)
{
    const auto field = routeTo(w, to);
    if (!field)
        return 1e30f;
    // The junction it comes to next (the one after, if it's already turning).
    int nx = a.lx, nz = a.lz;
    Heading h = a.heading;
    step(nx, nz, h);
    if (a.pathS.size() >= 2 && a.s > a.pathS[1] - 6.0f && !a.deadEnd) {
        h = a.next;
        step(nx, nz, h);
    }
    const float getThere = glm::length(streets::junctionCentre(w, nx, nz) - glm::vec2(a.position.x, a.position.z)) / 12.5f;
    if (nx + nz * field->side == field->target)
        return getThere;
    return getThere + std::min({field->at(nx, nz, h), field->at(nx, nz, turnLeft(h)), field->at(nx, nz, turnRight(h))});
}

void TrafficSystem::setDestination(const World& w, TrafficAgent& a, glm::vec2 destination, bool planned)
{
    a.orders.active = true;
    a.orders.destination = destination;
    // Far off: a planned route. Close by (a chase, the last few blocks), turning toward it is enough.
    const bool far = glm::length(glm::vec2(a.position.x, a.position.z) - destination) > 250.0f;
    if (a.unit)
        a.route = far || planned ? routeTo(w, destination) : nullptr;
    a.arrived = false;
    // Pick the turn at the next junction again (unless already turning through it).
    if (a.pathS.size() >= 2 && a.s < a.pathS[1] - 6.0f) {
        int nx = a.lx, nz = a.lz;
        step(nx, nz, a.heading);
        bool deadEnd = false;
        const Heading next = bestTurn(w, a, nx, nz, deadEnd);
        if (next != a.next || deadEnd != a.deadEnd) {
            a.next = next;
            a.deadEnd = deadEnd;
            buildPath(w, a);
        }
    }
}

void TrafficSystem::rejoin(const World& w, TrafficAgent& a)
{
    // The junction behind the car, and the road from it that runs the way the car faces.
    const glm::vec2 pos{a.position.x, a.position.z};
    const glm::vec2 fwd{std::sin(a.yaw), std::cos(a.yaw)};
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = pos - w.origin() - glm::vec2(rw * 0.5f);
    const int gx = int(std::round(rel.x / pitch)), gz = int(std::round(rel.y / pitch));
    float best = 1e30f;
    int bx = gx, bz = gz;
    Heading bh = Heading::PosX;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int k = 0; k < 4; ++k) {
                const int lx = gx + dx, lz = gz + dz;
                const Heading h = Heading(k);
                if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
                    continue;
                const glm::vec2 c = streets::junctionCentre(w, lx, lz), d = headingDir(h);
                const glm::vec2 q = pos - c;
                const float along = glm::dot(q, d);
                if (along < -2.0f || along > pitch + 2.0f)
                    continue;
                const float off = std::abs(glm::dot(q, rightOf(d)) - streets::laneOffset(w));
                const float cost = off + (1.0f - glm::dot(fwd, d)) * 6.0f;
                if (cost < best) {
                    best = cost;
                    bx = lx;
                    bz = lz;
                    bh = h;
                }
            }
    if (best > 1e29f)
        return;
    const uint32_t seed = a.driverSeed;
    if (startRoute(w, a, bx, bz, bh, seed)) {
        float lateral = 0.0f;
        a.s = project(a, pos, -5.0f, a.pathS.back(), lateral);
    }
    a.lostTime = 0.0f;
}

TrafficAgent* TrafficSystem::findAgent(uint32_t id)
{
    for (auto& a : m_agents)
        if (a->id == id)
            return a.get();
    return nullptr;
}

void TrafficSystem::removeAgent(uint32_t id)
{
    for (size_t i = 0; i < m_agents.size(); ++i)
        if (m_agents[i]->id == id) {
            if (m_agents[i]->car)
                m_cars.remove(m_agents[i]->car);
            m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
            return;
        }
}

TrafficAgent* TrafficSystem::spawnService(const World& w, int model, uint32_t paint, glm::vec2 near, glm::vec2 toward,
                                          uint32_t unit)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = near - w.origin() - glm::vec2(rw * 0.5f);
    const int gx = int(std::round(rel.x / pitch)), gz = int(std::round(rel.y / pitch));
    auto agent = std::make_unique<TrafficAgent>();
    TrafficAgent& a = *agent;
    a.unit = unit;
    a.orders.active = true;
    a.orders.destination = toward;
    a.route = routeTo(w, toward);
    a.driverSeed = uint32_t(hashOf(unit, 5150));
    // The nearest junction with a road, and the road from it heading most toward the destination.
    bool placed = false;
    for (int ring = 1; ring <= 3 && !placed; ++ring) {
        float best = 1e30f;
        int blx = 0, blz = 0;
        Heading bh = Heading::PosX;
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx) {
                // The first ring also looks at the junctions next door (`near` may be mid-block).
                if (std::max(std::abs(dx), std::abs(dz)) != ring && !(ring == 1 && dx == 0 && dz == 0))
                    continue;
                for (int k = 0; k < 4; ++k) {
                    const Heading h = Heading(k);
                    if (streets::roadFrom(w, gx + dx, gz + dz, h) == RoadKind::None)
                        continue;
                    const glm::vec2 c = streets::junctionCentre(w, gx + dx, gz + dz);
                    const glm::vec2 far = c + headingDir(h) * pitch;
                    float cost = glm::length(c - near) * 0.5f + glm::length(far - toward);
                    if (a.route) {
                        const float t = a.route->at(gx + dx, gz + dz, h);
                        cost = glm::length(c - near) * 0.5f + (t < 1e29f ? t * 12.5f : 1e20f);
                    }
                    // Strongly prefer the road `near` is actually on (a station's bay is mid-block).
                    const glm::vec2 e = far - c;
                    const float t = std::clamp(glm::dot(near - c, e) / glm::dot(e, e), 0.0f, 1.0f);
                    cost += glm::length(near - (c + e * t)) * 6.0f;
                    if (cost < best) {
                        best = cost;
                        blx = gx + dx;
                        blz = gz + dz;
                        bh = h;
                    }
                }
            }
        if (best < 1e29f)
            placed = startRoute(w, a, blx, blz, bh, a.driverSeed);
    }
    if (!placed)
        return nullptr;
    a.s = 4.0f;
    {
        // Start level with `near` (out of the station's doors), when it's on this road.
        float lateral = 0.0f;
        const float sNear = project(a, near, 0.0f, a.pathS.back() - 2.0f, lateral);
        if (glm::length(pointAt(a, sNear) - near) < 12.0f)
            a.s = std::max(sNear, 0.5f);
    }
    a.id = m_nextId++;
    a.model = model;
    a.paint = paint;
    a.speedFactor = 1.0f;
    a.gap = 2.0f;
    const CarModelData& md = m_models[size_t(model)];
    a.halfLength = md.halfExtents.z;
    a.halfWidth = md.halfExtents.x;
    glm::vec2 tan{0.0f, 1.0f};
    const glm::vec2 p = pointAt(a, a.s, &tan);
    a.position = a.previousPosition = {p.x, streets::roadHeight(w, p), p.y};
    a.yaw = a.previousYaw = yawOf(tan);
    a.speed = 0.0f;
    m_agents.push_back(std::move(agent));
    return m_agents.back().get();
}

bool TrafficSystem::deadlocked(const TrafficAgent& a, const char** why) const
{
    const char* dummy = nullptr;
    const char*& r = why ? *why : dummy;
    const auto carIdOf = [](const TrafficAgent& t) { return t.car ? t.car->id : (0x80000000u | t.id); };
    if (a.waitOn == 0)
        return r = "not a car", false; // (a person, cones, a flagger's stop: those it waits for, never pushes round)
    std::vector<const TrafficAgent*> line{&a};
    uint32_t next = a.waitOn;
    for (int hop = 0; hop < 8; ++hop) {
        const TrafficAgent* b = nullptr;
        for (const auto& t : m_agents)
            if (carIdOf(*t) == next) {
                b = t.get();
                break;
            }
        if (!b)
            return r = "not traffic", true; // (not traffic: a parked car, a wreck)
        for (size_t i = 0; i < line.size(); ++i)
            if (line[i] == b) {
                // Round in a loop: one of them gives way, not all at once. Everyday traffic before a bus or an
                // ambulance, then the lowest id; after twice the wait, anyone in the loop who can.
                bool everyday = false;
                for (size_t k = i; k < line.size(); ++k)
                    everyday |= line[k]->unit == 0;
                uint32_t lowest = 0xFFFFFFFFu;
                for (size_t k = i; k < line.size(); ++k)
                    if (!everyday || line[k]->unit == 0)
                        lowest = std::min(lowest, line[k]->id);
                r = "a loop";
                if (std::getenv("REDLINE_JAM_LOG") && (lowest == a.id || a.stuckTime > (a.unit ? 40.0f : 120.0f)))
                    for (size_t k = i; k < line.size(); ++k) {
                        const TrafficAgent& m = *line[k];
                        float lat = 0.0f;
                        project(m, glm::vec2(m.position.x, m.position.z), m.s - 6.0f, m.s + 6.0f, lat);
                        glm::vec2 tan{0.0f, 1.0f};
                        pointAt(m, m.s, &tan);
                        std::printf("[jam]   %u (car %x) at %.1f %.1f yaw %.2f (lane %.2f), off its lane %.1f, swerve %.1f, overtake %.1f, "
                                    "speed %.1f, mode %d, %s, unit %u, stuck %.0f s, waits on %d (car %x)\n",
                                    m.id, carIdOf(m), double(m.position.x), double(m.position.z), double(m.yaw), double(yawOf(tan)),
                                    double(lat), double(m.swerve), double(m.overtake), double(m.speed), int(m.mode),
                                    m.car ? "a car" : "a ghost", m.unit, double(m.stuckTime), m.waitWhy, m.waitOn);
                    }
                return lowest == a.id || a.stuckTime > (a.unit ? 40.0f : 120.0f);
            }
        if (b->speed > 0.5f)
            return false; // it's moving: a queue
        if (b->hold)
            return r = "parked in the lane", !b->unit; // parked in the lane (a service vehicle at its job: they go round that anyway)
        if (b->mode != TrafficAgent::Mode::Driving)
            return r = "crashed or abandoned", true; // crashed or abandoned
        if (b->waitWhy == 1 || b->waitWhy >= 3)
            return false;    // a light, someone in the road, the player
        if (b->waitWhy == 0)
            return r = "stopped for nothing", b->stuckTime > 10.0f; // stopped for nothing it can see (wedged)
        line.push_back(b);
        next = b->waitOn;
    }
    return false;
}

bool TrafficSystem::advanceRoute(const World& w, TrafficAgent& a, uint32_t seed)
{
    if (a.deadEnd)
        return false;
    const float total = a.pathS.back();
    int nx = a.lx, nz = a.lz;
    step(nx, nz, a.heading);
    const Heading h = a.next;
    if (!startRoute(w, a, nx, nz, h, seed))
        return false;
    a.s -= total;
    return true;
}

glm::vec2 TrafficSystem::pointAt(const TrafficAgent& a, float s, glm::vec2* tangent) const
{
    const auto& p = a.path;
    const auto& ps = a.pathS;
    if (tangent)
        *tangent = glm::vec2(0.0f, 1.0f); // (no path yet: every caller still gets a direction, never stack garbage)
    if (p.size() < 2)
        return p.empty() ? glm::vec2(0.0f) : p[0];
    if (s >= ps.back()) {
        // Past the end: carry straight on the way the path leaves.
        const glm::vec2 dir = glm::normalize(p.back() - p[p.size() - 2]);
        if (tangent) *tangent = dir;
        return p.back() + dir * (s - ps.back());
    }
    if (s <= 0.0f) {
        const glm::vec2 dir = glm::normalize(p[1] - p[0]);
        if (tangent) *tangent = dir;
        return p[0] + dir * s;
    }
    size_t i = size_t(std::upper_bound(ps.begin(), ps.end(), s) - ps.begin());
    i = std::clamp<size_t>(i, 1, p.size() - 1);
    const float len = ps[i] - ps[i - 1];
    const float t = len > 1e-4f ? (s - ps[i - 1]) / len : 0.0f;
    const glm::vec2 dir = len > 1e-4f ? (p[i] - p[i - 1]) / len : glm::vec2(0, 1);
    if (tangent) *tangent = dir;
    return glm::mix(p[i - 1], p[i], t);
}

float TrafficSystem::project(const TrafficAgent& a, glm::vec2 q, float s0, float s1, float& lateral) const
{
    // Nearest point of the path (extended straight past its end) between s0 and s1.
    float best = 1e30f, bestS = s0;
    lateral = 1e30f;
    const auto& p = a.path;
    const auto& ps = a.pathS;
    auto consider = [&](glm::vec2 x0, glm::vec2 x1, float sx0) {
        const glm::vec2 e = x1 - x0;
        const float len2 = glm::dot(e, e), len = std::sqrt(len2);
        float t = len2 > 1e-6f ? glm::dot(q - x0, e) / len2 : 0.0f;
        // Only the part of this piece inside [s0, s1]. (Clamping to the whole piece and then dropping a
        // nearest point outside the window instead snapped a car behind onto the start of the NEXT
        // piece: s ahead, lateral 0. The car in front then waited on the one behind it, for good.)
        const float tMin = len > 1e-3f ? std::max(0.0f, (s0 - sx0) / len) : 0.0f;
        const float tMax = len > 1e-3f ? std::min(1.0f, (s1 - sx0) / len) : 1.0f;
        if (tMin > tMax + 1e-4f)
            return;
        t = std::clamp(t, tMin, tMax);
        const float sHere = sx0 + t * len;
        const glm::vec2 c = x0 + e * t;
        const float d = glm::length(q - c);
        if (d < best) {
            best = d;
            bestS = sHere;
            // Signed: + to the right of the path.
            const glm::vec2 dir = len2 > 1e-6f ? e / std::sqrt(len2) : glm::vec2(0, 1);
            lateral = glm::dot(q - c, rightOf(dir));
        }
    };
    for (size_t i = 1; i < p.size(); ++i) {
        if (ps[i] < s0 || ps[i - 1] > s1)
            continue;
        consider(p[i - 1], p[i], ps[i - 1]);
    }
    if (p.size() >= 2 && s1 > ps.back()) {
        const glm::vec2 dir = glm::normalize(p.back() - p[p.size() - 2]);
        consider(p.back(), p.back() + dir * (s1 - ps.back()), ps.back());
    }
    if (p.size() >= 2 && s0 < 0.0f) {
        const glm::vec2 dir = glm::normalize(p[1] - p[0]);
        consider(p[0] + dir * s0, p[0], s0);
    }
    return bestS;
}

// ---- Spawning ------------------------------------------------------------------

void TrafficSystem::spawnAround(const World& w, const glm::vec3& centre, bool initial)
{
    const glm::vec2 c{centre.x, centre.z};
    const float busy = streets::trafficDensity(w, c);
    const int target = std::min(maxCars, int(8.0f + 100.0f * busy));
    if (int(m_agents.size()) >= target)
        return;
    const float pitch = w.pitch();
    const int reach = int(ghostRange / pitch);
    const int cx = w.blockX(c.x), cz = w.blockZ(c.y);
    for (int attempt = 0; attempt < (initial ? 400 : 4) && int(m_agents.size()) < target; ++attempt) {
        Random rng(hashOf(++m_rng, 1717));
        const int lx = cx + rng.range(-reach, reach), lz = cz + rng.range(-reach, reach);
        const Heading h = Heading(rng.range(0, 3));
        if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
            continue;
        auto agent = std::make_unique<TrafficAgent>();
        TrafficAgent& a = *agent;
        a.driverSeed = rng.next();
        if (!startRoute(w, a, lx, lz, h, a.driverSeed))
            continue;
        a.s = rng.range(2.0f, std::max(2.5f, a.pathS[1] - 12.0f));
        const glm::vec2 p = pointAt(a, a.s);
        const float dist = glm::length(p - c);
        // Ghosts appear out of the player's way: never right next to them,
        // and (after the start) only well out of physics range.
        if (dist > ghostRange - 20.0f || dist < (initial ? 45.0f : physicsRange + 70.0f))
            continue;
        // Fewer cars where the streets are quiet.
        if (!rng.chance(0.25f + streets::trafficDensity(w, p)))
            continue;
        // Room on the road.
        bool clear = true;
        for (const auto& o : m_agents)
            if (glm::length(glm::vec2(o->position.x, o->position.z) - p) < 14.0f) {
                clear = false;
                break;
            }
        if (!clear)
            continue;
        a.id = m_nextId++;
        a.model = w.springfield() ? periodCarModel(w.settings().year, rng.range(0.0f, 1.0f)) : pickTrafficModel(rng);
        // A supercar now and then, through the wealthy districts only.
        if (!w.springfield())
            if (const int ex = exoticModelAt(w, p, rng.range(0.0f, 1.0f), 1.0f / 40.0f); ex >= 0)
                a.model = ex;
        // A van or truck at work (parcels, trades, a move, a box of stock): about one car in fourteen.
        if (!w.springfield())
            if (const int cm = commercialModelAt(rng.range(0.0f, 1.0f), 0.07f); cm >= 0)
                a.model = cm;
        if (a.model < 0)
            return; // before the game's first car: the streets are empty
        a.paint = rng.next();
        a.speedFactor = rng.range(0.86f, 1.08f);
        a.gap = rng.range(1.6f, 3.0f);
        const CarModelData& md = m_models[size_t(a.model)];
        a.halfLength = md.halfExtents.z;
        a.halfWidth = md.halfExtents.x;
        glm::vec2 tan{0.0f, 1.0f};
        pointAt(a, a.s, &tan);
        a.position = a.previousPosition = {p.x, streets::roadHeight(w, p), p.y};
        a.yaw = a.previousYaw = yawOf(tan);
        a.speed = streets::speedLimit(a.road) * a.speedFactor * rng.range(0.4f, 0.9f);
        m_agents.push_back(std::move(agent));
    }
}

void TrafficSystem::makePhysical(TrafficAgent& a)
{
    const glm::vec3 p = a.position;
    const RayHit hit = m_physics.castRay(p + glm::vec3(0, 2.5f, 0), p - glm::vec3(0, 3.0f, 0));
    if (!hit.hit || !solidAhead(a))
        return; // no road under it (or just ahead of it) yet: stay a ghost for now
    // Something solid where it would appear (a car, a wreck): stay a ghost until it's clear.
    const glm::vec3 along(std::sin(a.yaw) * a.halfLength, 0.0f, std::cos(a.yaw) * a.halfLength);
    for (float t : {-0.9f, 0.0f, 0.9f}) {
        const glm::vec3 q = p + along * t;
        const RayHit any = m_physics.castRay(q + glm::vec3(0, 2.5f, 0), q - glm::vec3(0, 3.0f, 0), false);
        if (any.hit && any.point.y > hit.point.y + 0.3f)
            return;
    }
    Car* car = m_cars.spawn(a.model, a.paint, glm::vec3(p.x, hit.point.y + 0.04f, p.z), a.yaw);
    if (!car)
        return;
    car->traffic = true;
    car->aiDriving = true;
    const glm::vec3 fwd(std::sin(a.yaw), 0.0f, std::cos(a.yaw));
    m_physics.bodies().SetLinearVelocity(car->vehicle->body(), toJolt(fwd * a.speed));
    a.car = car;
    a.lastDamage = car->damage;
}

uint32_t TrafficSystem::raycastGhost(const glm::vec3& from, const glm::vec3& dir, float range, float& distance,
                                     glm::vec3& normal) const
{
    uint32_t best = 0;
    distance = range;
    for (const auto& ap : m_agents) {
        const TrafficAgent& a = *ap;
        if (a.car)
            continue; // a physics car: the physics ray sees its body
        const glm::vec3 hy(0.0f, m_models[size_t(a.model)].halfExtents.y, 0.0f);
        // Its body box in the car's frame (the origin on the road, the roof at twice the half height).
        const glm::vec3 lo(-a.halfWidth, 0.12f, -a.halfLength), hi(a.halfWidth, 2.0f * hy.y, a.halfLength);
        const glm::vec3 rel = from - a.position;
        const float reach = glm::length(glm::vec3(a.halfWidth, hy.y * 2.0f, a.halfLength));
        const float along = -glm::dot(rel, dir);
        if (along < -reach || along > distance + reach || glm::length(rel + dir * along) > reach)
            continue;
        // Into the car's frame (yaw only: ghosts keep upright).
        const float c = std::cos(a.yaw), sn = std::sin(a.yaw); // forward = (sin, cos), right = (cos, -sin)
        const auto local = [&](const glm::vec3& v) { return glm::vec3(v.x * c - v.z * sn, v.y, v.x * sn + v.z * c); };
        const glm::vec3 o = local(rel), d = local(dir);
        float t0 = 0.0f, t1 = distance;
        int axis = -1;
        float sign = 0.0f;
        bool miss = false;
        for (int k = 0; k < 3 && !miss; ++k) {
            if (std::abs(d[k]) < 1e-6f) {
                miss = o[k] < lo[k] || o[k] > hi[k];
                continue;
            }
            float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k];
            float enterSign = -1.0f;
            if (ta > tb) {
                std::swap(ta, tb);
                enterSign = 1.0f;
            }
            if (ta > t0) {
                t0 = ta;
                axis = k;
                sign = enterSign;
            }
            t1 = std::min(t1, tb);
            miss = t0 > t1;
        }
        if (miss || axis < 0 || t0 >= distance)
            continue; // (axis < 0: the ray starts inside it)
        glm::vec3 n(0.0f);
        n[axis] = sign;
        // Back to the world: the inverse of local().
        normal = glm::vec3(n.x * c + n.z * sn, n.y, -n.x * sn + n.z * c);
        distance = t0;
        best = a.id;
    }
    return best;
}

Car* TrafficSystem::makeSolid(uint32_t agentId)
{
    for (const auto& ap : m_agents) {
        TrafficAgent& a = *ap;
        if (a.id != agentId)
            continue;
        if (!a.car)
            makePhysical(a);
        return a.car;
    }
    return nullptr;
}

bool TrafficSystem::solidAhead(const TrafficAgent& a) const
{
    // The collision streams in around the player; a car driving off the edge of what has loaded
    // would fall through the world, so it stays (or goes back to being) a ghost until it's there.
    const glm::vec2 fwd{std::sin(a.yaw), std::cos(a.yaw)};
    const float ahead = a.halfLength + 3.0f + a.speed * 0.8f;
    const glm::vec3 p = a.position + glm::vec3(fwd.x * ahead, 0.0f, fwd.y * ahead);
    return m_physics.castRay(p + glm::vec3(0, 3.0f, 0), p - glm::vec3(0, 4.0f, 0)).hit;
}

void TrafficSystem::makeGhost(TrafficAgent& a)
{
    if (!a.car)
        return;
    a.speed = std::max(0.0f, a.car->vehicle->state().forwardSpeed);
    m_cars.remove(a.car);
    a.car = nullptr;
}

// ---- Driving --------------------------------------------------------------------

void TrafficSystem::beforePhysics(const World& w, const glm::vec3& centre, const std::vector<TrafficObstacle>& people,
                                  float time, float dt)
{
    m_centre = centre;
    const glm::vec2 c{centre.x, centre.z};
    // Cars that left (the player took one, or it was tidied away) stop being traffic.
    for (size_t i = 0; i < m_agents.size();) {
        TrafficAgent& a = *m_agents[i];
        bool gone = false;
        if (a.car) {
            bool exists = false;
            for (const auto& car : m_cars.cars())
                if (car.get() == a.car) {
                    exists = true;
                    break;
                }
            if (!exists || !a.car->traffic)
                gone = true;
        }
        if (gone) {
            m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }

    spawnAround(w, centre, !m_started);
    m_started = true;

    // Everything drivers must not hit: every car, every person.
    m_obstacles = people;
    for (const auto& car : m_cars.cars()) {
        TrafficObstacle o;
        const glm::vec3 p = car->current.position;
        if (car->id == m_cars.playerCarId && p.y - w.groundHeight({p.x, p.z}) > kClearOverhead)
            continue; // flying over them
        const glm::vec3 f = car->current.rotation * glm::vec3(0, 0, 1);
        const CarModelData& md = m_models[size_t(car->model)];
        o.position = {p.x, p.z};
        o.forward = glm::length(glm::vec2(f.x, f.z)) > 0.1f ? glm::normalize(glm::vec2(f.x, f.z)) : glm::vec2(0, 1);
        const glm::vec3 v = car->vehicle->state().velocity;
        o.velocity = {v.x, v.z};
        o.halfLength = md.halfExtents.z;
        o.halfWidth = md.halfExtents.x;
        o.carId = car->id;
        o.player = car->id == m_cars.playerCarId;
        o.stalled = !o.player && glm::length(o.velocity) < 0.5f && (car->damage > 0.3f || !car->traffic);
        m_obstacles.push_back(o);
    }
    for (const auto& a : m_agents)
        if (a->car && a->mode != TrafficAgent::Mode::Driving)
            for (TrafficObstacle& o : m_obstacles)
                if (o.carId == a->car->id)
                    o.stalled = glm::length(o.velocity) < 0.5f; // crashed or abandoned in the road
    for (const auto& a : m_agents)
        if (a->car && a->unit)
            for (TrafficObstacle& o : m_obstacles)
                if (o.carId == a->car->id) {
                    o.siren = a->orders.siren && !a->hold;
                    o.parkedService = (a->hold || a->arrived) && !a->stopArm;
                    o.serviceDriving = !o.parkedService && a->mode == TrafficAgent::Mode::Driving;
                }
    for (const auto& a : m_agents)
        if (!a->car) {
            TrafficObstacle o;
            o.position = {a->position.x, a->position.z};
            o.forward = {std::sin(a->yaw), std::cos(a->yaw)};
            o.velocity = o.forward * a->speed;
            o.halfLength = a->halfLength;
            o.halfWidth = a->halfWidth;
            o.carId = 0x80000000u | a->id;
            o.siren = a->unit && a->orders.siren && !a->hold;
            o.parkedService = a->unit && (a->hold || a->arrived) && !a->stopArm;
            o.stalled = a->mode != TrafficAgent::Mode::Driving && !a->stopArm;
            m_obstacles.push_back(o);
        }

    m_stats.physics = m_stats.ghosts = m_stats.stoppedAtLights = 0;
    int conversions = 0;
    for (size_t i = 0; i < m_agents.size();) {
        TrafficAgent& a = *m_agents[i];
        const float dist = glm::length(glm::vec2(a.position.x, a.position.z) - c);
        // Ghost <-> physics car, as the player comes and goes.
        if (!a.car && dist < physicsRange && (conversions < 3 || a.unit) && a.mode == TrafficAgent::Mode::Driving &&
            a.squeeze <= 0.0f) {
            makePhysical(a);
            ++conversions;
        } else if (a.car && a.unit && !a.hold && ((a.wedgedTime > 10.0f && dist > 30.0f) || (a.wedgedTime > 40.0f && dist > 12.0f))) {
            // Wedged after a crash where the player isn't watching closely: it gets going again.
            makeGhost(a);
            a.squeeze = 8.0f;
            a.wedgedTime = 0.0f;
        } else if (a.car && a.unit && !a.hold && !a.arrived && a.stillTime > 75.0f && dist > 12.0f) {
            // Boxed in for over a minute (a crowd, a fight in the road, wrecks all round):
            // it finds a way through rather than wait there all day.
            makeGhost(a);
            a.squeeze = 8.0f;
            a.stillTime = 0.0f;
            a.blockedTime = 0.0f;
        } else if (a.car && a.unit && a.blockedTime > 24.0f && dist > 30.0f && !a.hold && !a.workingFree && a.overtake <= 0.0f) {
            // An emergency vehicle stuck in a jam away from the player: it slips through as a ghost. Not at 20 s, when
            // drive() has it back off and go round a car that won't move (both came due together and this won: a bus
            // held up 31 m from Teo vanished in plain sight, Linux CI, PR 320, CityServicesChecks "A bus held up behind
            // a car"), and not while it's doing that; if it's still stuck after, it goes.
            makeGhost(a);
            a.squeeze = 8.0f;
            a.blockedTime = 0.0f;
        } else if (a.car && !a.chauffeur && (dist > ghostAgainRange ||
                             (a.mode == TrafficAgent::Mode::Driving && !a.hold && !a.orders.chase && !solidAhead(a)))) {
            const bool healthy = a.unit || (a.mode == TrafficAgent::Mode::Driving && a.car->damage < 0.15f && a.lostTime == 0.0f &&
                                            (a.car->current.rotation * glm::vec3(0, 1, 0)).y > 0.9f);
            if (healthy) {
                makeGhost(a);
            } else {
                m_cars.remove(a.car);
                m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
                continue;
            }
        }
        if (a.vanish) {
            if (a.car)
                m_cars.remove(a.car);
            m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
            continue;
        }
        // Ghosts out of sight that have been stuck for ages (gridlock in a junction) go too.
        if (!a.car && !a.unit && (dist > ghostRange || a.mode != TrafficAgent::Mode::Driving ||
                                  (a.blockedTime > 30.0f && dist > physicsRange + 40.0f))) {
            m_agents.erase(m_agents.begin() + std::ptrdiff_t(i));
            continue;
        }
        drive(w, a, m_obstacles, time, dt);
        if (a.car) ++m_stats.physics; else ++m_stats.ghosts;
        ++i;
    }
}

namespace {

// Pedals and wheel to take a physics car toward `aim` (`look` metres off) at `want` m/s.
void steerCar(TrafficAgent& a, glm::vec2 pos, float speed, glm::vec2 aim, float look, float want)
{
    DriverInput& in = a.car->aiInput;
    in = {};
    const float e = want - speed;
    if (e > 0.0f)
        in.throttle = std::clamp(e * 0.3f + 0.2f, 0.0f, 1.0f);
    else if (speed > 1.5f)
        in.brake = std::clamp(-e * 0.25f, 0.0f, 1.0f);
    const glm::vec3 local = glm::inverse(a.car->current.rotation) * glm::vec3(aim.x - pos.x, 0.0f, aim.y - pos.y);
    const float alpha = std::atan2(local.x, std::max(local.z, 0.1f));
    const VehicleSettings& s = a.car->vehicle->settings();
    const float angle = std::atan(2.0f * s.wheelbase * std::sin(alpha) / look);
    in.steer = std::clamp(-angle / (s.maxSteerDegrees * kPi / 180.0f) * (1.0f + std::abs(speed) / 28.0f), -1.0f, 1.0f);
}

} // namespace

bool closeInFront(glm::vec2 pos, glm::vec2 fwd, float halfLength, float halfWidth, const TrafficObstacle& seen)
{
    const glm::vec2 r = seen.position - pos;
    // Its extent along and across my path, whichever way it faces.
    const float c = std::abs(glm::dot(seen.forward, fwd)), sn = std::abs(glm::dot(seen.forward, rightOf(fwd)));
    const float gap = glm::dot(r, fwd) - halfLength - (c * seen.halfLength + sn * seen.halfWidth);
    return glm::dot(r, fwd) > 0.0f && gap < 9.0f &&
           std::abs(glm::dot(r, rightOf(fwd))) < halfWidth + c * seen.halfWidth + sn * seen.halfLength + 0.4f;
}

void TrafficSystem::drive(const World& w, TrafficAgent& a, const std::vector<TrafficObstacle>& obstacles, float time,
                          float dt)
{
    a.previousPosition = a.position;
    a.previousYaw = a.yaw;
    a.modeTime += dt;
    a.stillTime = (a.unit && !a.hold && !a.arrived && a.speed < 0.8f) ? a.stillTime + dt : 0.0f;
    a.hornCooldown = std::max(0.0f, a.hornCooldown - dt);
    Random rng(hashOf(a.driverSeed, a.id, uint64_t(time * 10.0f)));

    // Where it is now.
    glm::vec2 pos{a.position.x, a.position.z};
    float speed = a.speed;
    glm::vec2 fwd{std::sin(a.yaw), std::cos(a.yaw)};
    if (a.car) {
        const VehicleState& vs = a.car->vehicle->state();
        a.position = vs.position;
        pos = {vs.position.x, vs.position.z};
        const glm::vec3 f3 = vs.rotation * glm::vec3(0, 0, 1);
        fwd = glm::length(glm::vec2(f3.x, f3.z)) > 0.1f ? glm::normalize(glm::vec2(f3.x, f3.z)) : fwd;
        a.yaw = yawOf(fwd);
        speed = vs.forwardSpeed;
        a.speed = std::max(0.0f, speed);
        float lateral = 0.0f;
        a.s = project(a, pos, a.s - 6.0f, a.s + 14.0f, lateral);
        if (std::abs(lateral - a.swerve) > 4.5f && !a.hold)
            a.lostTime += dt;
        else
            a.lostTime = 0.0f;
        if (a.unit && a.lostTime > 1.5f && !a.hold) {
            // An emergency vehicle off its road (a chase, a crash): find the road again.
            rejoin(w, a);
        }
        // A crash: stop, put the hazards on (later), honk, carry on if the car still goes.
        if (a.car->damage > a.lastDamage + 0.02f) {
            if (a.unit) {
                a.lastDamage = a.car->damage; // emergency crews keep going
            } else if (a.mode == TrafficAgent::Mode::Driving) {
                a.mode = TrafficAgent::Mode::Crashed;
                a.modeTime = 0.0f;
                ++m_stats.crashes;
            }
            a.lastDamage = a.car->damage;
        }
        if ((!a.unit && (a.lostTime > 4.0f || a.car->damage > 0.5f)) || (a.car->current.rotation * glm::vec3(0, 1, 0)).y < 0.5f)
            a.mode = TrafficAgent::Mode::Abandoned;
    }

    // Parked at a scene (or wherever it was told to wait): engine on, handbrake on.
    if (a.hold) {
        a.braking = false;
        if (a.car) {
            a.car->aiInput = {};
            a.car->aiInput.handbrake = true;
            // Knocked rolling (someone ran into it): stand on the pedal that stops it. Rolling back, that's
            // the throttle: the brake pedal would put it in reverse, and it'd drive off with no one in it.
            if (speed > 0.9f)
                a.car->aiInput.brake = 1.0f;
            else if (speed < -0.9f)
                a.car->aiInput.throttle = 1.0f;
        } else if (a.orders.parkAcross) {
            a.speed = 0.0f;
            a.position = {a.orders.parkAt.x, streets::roadHeight(w, a.orders.parkAt), a.orders.parkAt.y};
            a.yaw = a.orders.parkYaw;
        } else {
            a.speed = 0.0f;
            glm::vec2 tan{0.0f, 1.0f};
            const glm::vec2 p = pointAt(a, a.s, &tan) + rightOf(tan) * a.swerve;
            if (a.path.size() >= 2 && std::isfinite(p.x) && std::isfinite(p.y)) {
                a.position = {p.x, streets::roadHeight(w, p), p.y};
                a.yaw = yawOf(tan);
            } else if (std::getenv("TRAFFIC_DEBUG")) {
                std::printf("TRAFFIC: held agent %u (unit %d) has no path: s %.1f, %zu points\n", a.id, int(a.unit), a.s, a.pathS.size());
            }
        }
        return;
    }

    // Pulling across the road for a roadblock.
    if (a.orders.parkAcross && a.mode == TrafficAgent::Mode::Driving) {
        const glm::vec2 to = a.orders.parkAt - pos;
        const float dist = glm::length(to);
        if (!a.car) {
            const float go = std::min(dist, 5.0f * dt);
            const float turn = wrapAngle(a.orders.parkYaw - a.yaw);
            const glm::vec2 p = dist > 1e-3f ? pos + to / dist * go : pos;
            a.position = {p.x, streets::roadHeight(w, p), p.y};
            a.yaw += std::clamp(turn, -1.6f * dt, 1.6f * dt);
            a.speed = dist > 0.1f ? 5.0f : 0.0f;
            a.hold = dist < 0.1f && std::abs(turn) < 0.05f;
            return;
        }
        a.wedgedTime = std::abs(speed) < 0.5f ? a.wedgedTime + dt : 0.0f;
        if (dist < 1.6f || a.wedgedTime > 3.0f) {
            a.wedgedTime = 0.0f;
            a.hold = true;
            return;
        }
        steerCar(a, pos, speed, a.orders.parkAt, std::max(dist, 3.0f), 4.5f);
        return;
    }

    // Moved past the end of this road and junction: on to the next.
    while (a.s > a.pathS.back() && !a.deadEnd)
        if (!advanceRoute(w, a, a.driverSeed + uint32_t(legacyBlock(a.lx) * 31 + legacyBlock(a.lz))))
            break;

    if (a.mode == TrafficAgent::Mode::Abandoned) {
        if (a.car) {
            a.car->aiDriving = false; // the driver gives up: handbrake on
            a.car->aiInput = {};
        }
        return;
    }
    if (a.mode == TrafficAgent::Mode::Crashed) {
        if (a.modeTime > 0.4f && a.hornCooldown <= 0.0f && rng.chance(0.5f)) {
            m_horns.push_back({a.position, rng.range(0.8f, 1.6f), rng.range(0.9f, 1.15f)});
            a.hornCooldown = rng.range(2.5f, 5.0f);
        }
        if (a.modeTime > rng.range(6.0f, 9.0f) && a.car && a.car->damage < 0.35f) {
            a.mode = TrafficAgent::Mode::Driving;
            a.modeTime = 0.0f;
        }
        if (a.car) {
            a.car->aiInput = {};
            a.car->aiInput.handbrake = std::abs(speed) < 1.0f;
            a.car->aiInput.brake = std::abs(speed) >= 1.0f ? 1.0f : 0.0f;
        }
        return;
    }

    // --- How fast to go ---
    // Rain, snow, slush and ice (winter S2): slower, gentler on the brakes,
    // more room to the car ahead. Lights and sirens push on a bit harder.
    const float roadGrip = gripAt ? gripAt(pos) : 1.0f;
    const weather::WinterCaution wc = weather::winterCaution(roadGrip);
    const float comfortBrake = kComfortBrake * wc.braking, firmBrake = kFirmBrake * wc.braking;
    const bool siren = a.unit && a.orders.siren;
    const float limit = (siren ? std::min(streets::speedLimit(a.road) * 1.55f, 26.0f) : streets::speedLimit(a.road) * a.speedFactor) *
                        (siren ? std::sqrt(wc.speed) : wc.speed);
    float target = limit;
    if (a.unit && a.orders.speedCap > 0.0f)
        target = std::min(target, a.orders.speedCap);
    const float front = a.s + a.halfLength; // the front bumper, along the path

    const float roadLen = a.pathS[1];
    // Something in the sky (or a car that wasn't there a moment ago). Never stopped in a junction.
    if (spectacle.id && !a.unit && a.gawkedAt != spectacle.id && a.s < roadLen - 4.0f) {
        const glm::vec2 to = glm::vec2(spectacle.at.x, spectacle.at.z) - pos;
        const float away = glm::length(to);
        if (away < spectacle.radius && (away < 15.0f || glm::dot(to, fwd) > 0.0f)) {
            a.gawkedAt = spectacle.id;
            Random look(hashOf(a.driverSeed, spectacle.id, 0x6A3C));
            if (look.chance(spectacle.alarming ? 0.9f : 0.65f)) {
                a.gawkFor = look.range(5.0f, spectacle.alarming ? 14.0f : 9.0f);
                ++m_gawkers;
            }
        }
    }
    if (a.gawkFor > 0.0f) {
        a.gawkFor -= dt;
        target = std::min(target, a.driverSeed % 3u == 0u ? 2.2f : 0.0f); // one in three creeps past, the rest stop where they are
    }
    // Slow for the turn.
    if (a.next != a.heading && !a.deadEnd) {
        const float turnSpeed = (a.next == turnRight(a.heading) ? 4.6f : 6.2f) * (siren ? 1.25f : 1.0f) *
                                std::sqrt(std::clamp(roadGrip, 0.3f, 1.0f)); // cornering grip goes as the square root
        const float toTurn = std::max(0.0f, roadLen - front);
        if (a.s < a.pathS.back())
            target = std::min(target, std::sqrt(turnSpeed * turnSpeed + 2.0f * comfortBrake * toTurn));
    }
    // A dead end: stop at the end of the road.
    float stopAt = 1e30f; // front bumper must stop by here
    if (a.deadEnd)
        stopAt = roadLen - 2.0f;

    // The junction ahead: lights, or an all-way stop.
    int bx = a.lx, bz = a.lz;
    step(bx, bz, a.heading);
    const float stopLine = roadLen - kStopLineBack;
    const bool beforeLine = front < stopLine + 0.6f;
    const bool ax = alongX(a.heading);
    const Signal light = streets::signalFor(w, bx, bz, ax, time);
    bool waitingAtLight = false;
    // An emergency vehicle stuck behind us for a while: edge through the red to let it by.
    const bool clearingWay = !a.unit && a.sirenWait > 4.0f;
    if ((siren || clearingWay) && beforeLine && !a.deadEnd && (light == Signal::Red || light == Signal::Yellow ||
                                              (light == Signal::None && streets::armCount(w, bx, bz) >= 3))) {
        // Lights and siren: through the junction, but slowly enough to stop for anyone in it.
        const float toLine = std::max(0.0f, stopLine - front);
        // (Out of sight, where nothing can cross in front for real, a little quicker.)
        const float through = siren && !a.car ? 10.0f : 6.5f;
        target = std::min(target, std::sqrt(through * through + 2.0f * firmBrake * toLine));
        const glm::vec2 jc = streets::junctionCentre(w, bx, bz);
        for (const TrafficObstacle& o : obstacles)
            if (!o.person && glm::length(o.velocity) > 2.0f && glm::length(o.position - jc) < w.roadWidth() * 0.5f + 2.0f &&
                std::abs(glm::dot(glm::normalize(o.velocity), headingDir(a.heading))) < 0.5f && toLine < 12.0f) {
                stopAt = std::min(stopAt, stopLine); // someone crossing in front: wait for them
                break;
            }
    } else if (beforeLine && !a.deadEnd) {
        const float toLine = stopLine - front;
        if (light == Signal::Red) {
            stopAt = std::min(stopAt, stopLine);
            waitingAtLight = true;
        } else if (light == Signal::Yellow) {
            // Stop if there's room to do it comfortably; otherwise go through.
            if (toLine > speed * speed / (2.0f * 4.0f) + 1.0f) {
                stopAt = std::min(stopAt, stopLine);
                waitingAtLight = true;
            }
        } else if (light == Signal::None && streets::armCount(w, bx, bz) >= 3) {
            // All-way stop: come to a full stop, then go when the junction is clear.
            const glm::vec2 jc = streets::junctionCentre(w, bx, bz);
            bool boxBusy = false;
            for (const TrafficObstacle& o : obstacles)
                // (After a few seconds' wait, a car standing still in the box no longer counts: it's
                // waiting on us, or stuck, and the car-ahead check below still stops us short of it.
                // Two drivers each waiting for the other would otherwise sit there for good.)
                if (!o.person && o.carId != (a.car ? a.car->id : (0x80000000u | a.id)) &&
                    !(a.stoppedAt > 4.0f && glm::length(o.velocity) < 0.3f) &&
                    std::abs(o.position.x - jc.x) < w.roadWidth() * 0.5f + 1.0f &&
                    std::abs(o.position.y - jc.y) < w.roadWidth() * 0.5f + 1.0f)
                    boxBusy = true;
            if (toLine < 1.2f && std::abs(speed) < 0.6f)
                a.stoppedAt += dt;
            if (a.stoppedAt < 0.9f || boxBusy)
                stopAt = std::min(stopAt, stopLine);
        }
        if (light == Signal::Green && a.next == turnLeft(a.heading)) {
            // Turning left: give way to oncoming traffic.
            const glm::vec2 jc = streets::junctionCentre(w, bx, bz);
            const glm::vec2 d = headingDir(a.heading);
            for (const TrafficObstacle& o : obstacles) {
                if (o.person)
                    continue;
                const glm::vec2 rel = o.position - jc;
                const float ahead = glm::dot(rel, d);       // the far side of the junction
                const float side = glm::dot(rel, rightOf(d)); // oncoming lane is to our left (negative)
                const float closing = -glm::dot(o.velocity, d);
                if (ahead > 0.0f && ahead < 38.0f && side < -0.5f && side > -5.0f && closing > 1.5f) {
                    stopAt = std::min(stopAt, stopLine);
                    break;
                }
            }
        }
    }
    // Sent somewhere: pull over and stop there.
    float pullOver = 0.0f;
    if (a.unit && a.orders.active && !a.orders.chase) {
        float lateral = 0.0f;
        const float sDest = project(a, a.orders.destination, a.s - 8.0f, a.pathS.back() + 30.0f, lateral);
        const float ahead = sDest - a.s;
        const float straight = glm::length(a.orders.destination - pos);
        // (Lateral alone isn't enough: a destination far off along the same line, past the end
        // of the window, has none.)
        const float off = glm::length(pointAt(a, sDest) - a.orders.destination);
        if (std::abs(lateral) < 18.0f && off < 18.0f && ahead > -6.0f && ahead < 80.0f) {
            stopAt = std::min(stopAt, sDest - a.orders.stopShort + a.halfLength);
            pullOver = a.orders.pullOver * std::clamp(1.0f - (ahead - a.orders.stopShort - 4.0f) / 26.0f, 0.0f, 1.0f);
            if (std::abs(ahead - a.orders.stopShort) < 4.5f && std::abs(speed) < 0.8f) {
                a.arrived = true;
            }
        }
        if (straight < 7.0f + a.orders.stopShort && std::abs(speed) < 0.8f)
            a.arrived = true;
    }
    if (!beforeLine)
        a.stoppedAt = 0.0f;
    if (beforeLine && light == Signal::Red && front > stopLine + 0.6f)
        ++m_stats.redLightRuns;

    // The car (or person) ahead.
    a.distraction = std::max(0.0f, a.distraction - dt);
    if (a.distraction <= 0.0f && speed > 6.0f && rng.chance(dt * 0.004f))
        a.distraction = rng.range(1.2f, 2.4f); // eyes on the phone...
    const uint32_t selfId = a.car ? a.car->id : (0x80000000u | a.id);
    float obstacleStop = 1e30f, leadSpeed = 1e30f, personStop = 1e30f;
    const TrafficObstacle* blocker = nullptr;
    bool threat = false;
    bool easing = false; // squeezing past something close in front
    float threatSide = 0.0f;
    bool yieldToSiren = false;
    float yieldSide = 0.0f;
    // Traffic coming the other way just ahead, on the side we'd go round on.
    const auto oncomingNear = [&] {
        for (const TrafficObstacle& q : obstacles) {
            if (q.person || q.carId == selfId)
                continue;
            const glm::vec2 r = q.position - pos;
            if (glm::dot(r, fwd) > 0.0f && glm::length(r) < 40.0f && glm::dot(q.velocity, fwd) < -1.0f &&
                glm::dot(r, rightOf(fwd)) < -1.0f && glm::dot(r, rightOf(fwd)) > -6.0f)
                return true;
        }
        return false;
    };
    // Clear road behind it (m from its back bumper to the nearest thing in the strip it would back along, a little
    // wider than it as the nose swings out), a parked work truck or a crew's vehicle given an extra two metres.
    const auto roomBehind = [&] {
        float room = 1e9f;
        const glm::vec2 right = rightOf(fwd);
        for (const TrafficObstacle& o : obstacles) {
            if (o.carId == selfId)
                continue;
            const glm::vec2 rel = o.position - pos;
            const float ca = std::abs(glm::dot(o.forward, fwd)), cs = std::abs(glm::dot(o.forward, right));
            const float oAlong = ca * o.halfLength + cs * o.halfWidth, oAcross = cs * o.halfLength + ca * o.halfWidth;
            const float behind = -glm::dot(rel, fwd), across = std::abs(glm::dot(rel, right));
            if (behind <= 0.0f || across > a.halfWidth + oAcross + 0.9f)
                continue;
            room = std::min(room, behind - a.halfLength - oAlong - (o.parkedService ? 2.0f : 0.0f));
        }
        return room;
    };
    // Room to swing out: nothing beside it on the side it'll pass on, from just behind its back bumper to its
    // nose, within a metre and a bit of its flank (the nose swings out about that far while it backs).
    const auto sideClear = [&] {
        const glm::vec2 right = rightOf(fwd);
        for (const TrafficObstacle& o : obstacles) {
            if (o.carId == selfId || o.carId == a.waitOn)
                continue;
            const glm::vec2 rel = o.position - pos;
            const float along = glm::dot(rel, fwd), lat = glm::dot(rel, right);
            const float ohl = std::max(o.halfLength, o.halfWidth);
            // A car standing still wholly behind its back bumper isn't in the way: it backs off straight (roomBehind
            // keeps it clear of that car) and goes round forward, away from it. That car is often the one queued
            // behind it, waiting on it in turn: counting it, the two waited on each other for good (Windows CI,
            // PR 320, CityServicesChecks "A bus held up behind a car": car 3209 behind the bus's left flank).
            if (along + ohl < -a.halfLength && glm::length(o.velocity) < 0.5f)
                continue;
            if (along > -a.halfLength - ohl - 3.5f && along < a.halfLength + ohl + 0.5f && lat < -0.5f && lat > -(a.halfWidth + o.halfWidth + 1.2f))
                return false;
        }
        return true;
    };
    a.squeeze = std::max(0.0f, a.squeeze - dt);
    for (const TrafficObstacle& seen : obstacles) {
        if (seen.carId == selfId)
            continue;
        if (a.squeeze > 0.0f && !seen.person && !seen.player) {
            // Slipping past a jam of other ghosts. A physics car really is among them: it noses through at a walk.
            if (a.car)
                easing = easing || closeInFront(pos, fwd, a.halfLength, a.halfWidth, seen);
            continue;
        }
        if (seen.person && a.unit && !a.car && a.stillTime > 15.0f)
            continue; // out of sight and stuck behind people who won't move: they step aside
        if (seen.siren && !a.unit) {
            // Lights and siren behind (or coming the other way): pull over to the right and slow down.
            const glm::vec2 rel = seen.position - pos;
            const float dist = glm::length(rel);
            const float behind = -glm::dot(rel, fwd);
            const bool sameWay = glm::dot(seen.forward, fwd) > 0.5f;
            if ((sameWay && behind > 0.0f && dist < 55.0f) || (!sameWay && behind < 0.0f && dist < 30.0f &&
                                                                std::abs(glm::dot(rel, rightOf(fwd))) < 8.0f)) {
                yieldToSiren = true;
                yieldSide = sameWay ? 1.0f : 0.5f;
            }
        }
        // People: also where they'll be in a second (someone stepping off the kerb).
        for (int when = 0; when < (seen.person && glm::length(seen.velocity) > 0.5f ? 2 : 1); ++when) {
            TrafficObstacle o = seen;
            if (when == 1)
                o.position += o.velocity * 1.1f;
            const glm::vec2 rel = o.position - pos;
            if (glm::dot(rel, rel) > kLookAhead * kLookAhead)
                continue;
            float lateral = 0.0f;
            const float so = project(a, o.position, a.s - 1.0f, a.s + kLookAhead, lateral);
            lateral -= a.swerve; // relative to where the car actually is (swerving, pulled over, overtaking)
            const float alongMe = so - a.s;
            // The obstacle's size across and along my path.
            glm::vec2 tan{0.0f, 1.0f};
            pointAt(a, so, &tan);
            const float c = std::abs(glm::dot(o.forward, tan)), sn = std::abs(glm::dot(o.forward, rightOf(tan)));
            // A car on fire: keep 4 m back from it and pass it 2 m wide (ordinary drivers; crews drive right up).
            const bool berth = o.burning && !a.unit;
            const float extentAcross = c * o.halfWidth + sn * o.halfLength + (berth ? 2.0f : 0.0f);
            const float extentAlong = c * o.halfLength + sn * o.halfWidth + (berth ? 4.0f : 0.0f);
            const float clearance = a.halfWidth + extentAcross + (o.person ? 0.6f : 0.35f);

            // Someone coming at us fast (the player): brake hard and dodge.
            if (o.player && !o.person) {
                const glm::vec2 relV = o.velocity - fwd * std::max(speed, 0.0f);
                const float closing = -glm::dot(relV, glm::normalize(rel + glm::vec2(1e-4f)));
                const float distance = glm::length(rel) - a.halfLength - o.halfLength;
                if (closing > 7.0f && distance / closing < 1.6f && distance > 0.0f) {
                    threat = true;
                    threatSide = lateral;
                }
            }
            if (alongMe <= 0.0f || std::abs(lateral) > clearance)
                continue;
            const float edge = so - extentAlong; // its back, along my path
            if (!o.person && (o.parkedService || o.stalled || berth || (siren && glm::length(o.velocity) < 4.0f)) && alongMe < 30.0f &&
                a.overtake <= 0.0f && !a.orders.chase) {
                // Stopped emergency vehicles (or, on a siren, traffic that won't move): go round on the other side.
                bool oncoming = false;
                for (const TrafficObstacle& q : obstacles) {
                    if (q.person || q.carId == selfId || q.carId == seen.carId)
                        continue;
                    const glm::vec2 r = q.position - pos;
                    if (glm::dot(r, fwd) > 0.0f && glm::length(r) < 40.0f && glm::dot(q.velocity, fwd) < -1.0f &&
                        glm::dot(r, rightOf(fwd)) < -1.0f && glm::dot(r, rightOf(fwd)) > -6.0f)
                        oncoming = true;
                }
                if (!oncoming)
                    a.overtake = 3.0f + alongMe / 6.0f;
            }
            if (o.person && a.unit && a.car && a.blockedTime > 8.0f && alongMe < 15.0f && a.overtake <= 0.0f && !a.orders.chase)
                a.overtake = 3.0f + alongMe / 6.0f; // people who won't move (a fight in the road): go round them
            if (o.person)
                personStop = std::min(personStop, edge - 2.5f);
            else if (edge - a.gap * wc.gap < obstacleStop) {
                obstacleStop = edge - a.gap * wc.gap;
                leadSpeed = glm::dot(o.velocity, tan);
                blocker = &seen;
            }
        }
    }
    if (a.distraction > 0.0f && !threat && obstacleStop < 1e29f && blocker && !blocker->player)
        obstacleStop = 1e30f; // didn't see the car ahead stop...
    const bool personFirst = personStop < obstacleStop;
    obstacleStop = std::min(obstacleStop, personStop); // (but someone stepping out in front is always seen)

    // Stop lines: comfortable braking. Cars and people: firmer.
    const float toStop = stopAt - front;
    if (stopAt < 1e29f)
        target = std::min(target, toStop > 0.0f ? std::sqrt(2.0f * comfortBrake * toStop) * 0.95f : 0.0f);
    if (obstacleStop < 1e29f) {
        const float room = obstacleStop - front;
        float v = room > 0.0f ? std::sqrt(2.0f * firmBrake * room) : 0.0f;
        if (leadSpeed < 1e29f && room < 20.0f)
            v = std::min(v, std::max(leadSpeed, 0.0f) + room * 0.35f);
        target = std::min(target, v);
    }
    if (easing)
        target = std::min(target, 2.0f);
    if (threat)
        target = 0.0f;
    target = std::max(target, 0.0f);
    if (waitingAtLight && speed < 1.0f && front > stopLine - 8.0f)
        ++m_stats.stoppedAtLights;

    // Held up by someone standing still in front (the player, or a crash): honk.
    const bool heldUp = obstacleStop < 1e29f && obstacleStop - front < 6.0f && speed < 0.5f && (!waitingAtLight || a.unit);
    a.blockedTime = heldUp ? a.blockedTime + dt : 0.0f;
    if (speed < 0.5f) {
        a.waitWhy = threat ? 5 : heldUp && personFirst ? 3 : heldUp && blocker ? (blocker->player ? 4 : 2) : stopAt - front < 6.0f ? 1 : 0;
        a.waitOn = a.waitWhy == 2 ? blocker->carId : 0;
    } else {
        a.waitWhy = 0;
        a.waitOn = 0;
    }
    // An emergency vehicle that wants to go but isn't moving, with nothing in front of it:
    // wedged on a kerb, a wreck or its own crumpled bodywork after a crash.
    const bool wedged = a.unit && a.car && !a.hold && !a.arrived && target > 3.0f && speed < 0.6f && !heldUp && !threat;
    a.wedgedTime = wedged ? a.wedgedTime + dt : 0.0f;
    // An emergency vehicle deadlocked with a car (both in a junction, each waiting on the other): a car
    // out of sight (a ghost, no physics body near the player) quietly goes. One the player can see stays:
    // the deadlock is driven out of (backing off and going round, below), never vanished.
    if (a.unit && heldUp && blocker && !blocker->player && !blocker->person && a.blockedTime > 15.0f)
        for (auto& other : m_agents)
            if (!other->unit && (other->car ? other->car->id : (0x80000000u | other->id)) == blocker->carId) {
                if (!other->car)
                    other->vanish = true;
                break;
            }
    // Two emergency vehicles nose to nose at a scene, each waiting on the other: the one
    // without a siren stops waiting and eases through (physics sorts out the nudge).
    if (a.unit && a.car && heldUp && blocker && !blocker->player && !blocker->person && a.blockedTime > 12.0f &&
        (!a.orders.siren || a.blockedTime > 25.0f))
        for (const auto& other : m_agents)
            if (other->unit && (other->car ? other->car->id : (0x80000000u | other->id)) == blocker->carId) {
                a.squeeze = 4.0f;
                a.blockedTime = 0.0f;
                break;
            }
    // Anything else that has had an emergency vehicle stuck for half a minute (a wreck it
    // couldn't get round): it noses its way past.
    if (a.unit && a.car && heldUp && blocker && !blocker->player && !blocker->person && a.blockedTime > 30.0f) {
        a.squeeze = 4.0f;
        a.blockedTime = 0.0f;
    }
    // Held up for good behind a car that won't move (going nowhere, or two cars each waiting on the other,
    // too close to steer round): back off a few metres, then go round on the other side, as a driver would.
    // In plain sight, near the player or not: nothing vanishes or jumps.
    {
        const bool still = std::abs(speed) < 0.5f && !a.hold && !a.arrived && a.mode == TrafficAgent::Mode::Driving &&
                           !a.orders.chase && a.backUp <= 0.0f; // (going round something and not moving: still stuck)
        a.stuckTime = still ? a.stuckTime + dt : 0.0f;
        if (speed > 4.0f)
            a.backOffs = a.backOffWaits = 0; // (on its way again)
        const char* why = "";
        // (A bus or an ambulance sooner: everyday traffic sorts most knots out by itself in a minute.)
        if (a.car && a.stuckTime > (a.unit ? 20.0f : 60.0f) && a.waitWhy == 2 && a.backOffs < 2 && !oncomingNear() &&
            deadlocked(a, &why)) {
            const float room = roomBehind();
            const bool side = sideClear();
            if (room < 2.0f || !side) {
                // No room to back off, or none to get by just now (a car going by in the next lane, one pulled up
                // close behind): it looks again in a few seconds, for a couple of minutes. A look that finds no room
                // isn't one of its two tries: on Windows the next lane's traffic used both of them up while the bus
                // never moved (PRs 395 and 320, CityServicesChecks "A bus held up behind a car").
                const float wait = a.unit ? 20.0f : 60.0f;
                a.stuckTime = wait - 4.0f;
                if (++a.backOffWaits > 30) {
                    a.backOffs = 2; // (gives up: it waits on the car ahead)
                    a.stuckTime = 0.0f;
                }
                // (Said the first time and when it gives up, not at every look.)
                if (a.backOffWaits == 1 || a.backOffWaits > 30)
                    std::printf("[traffic] %s %u stuck behind car %x at %.1f %.1f: no room to back off and go round (%.1f m behind, %s), %s (%s)\n",
                                a.unit ? "unit" : "car", a.id, a.waitOn, double(pos.x), double(pos.y), double(std::min(room, 99.0f)),
                                side ? "clear beside" : "a car beside", a.backOffWaits > 30 ? "gives up and waits" : "looks again", why);
            } else {
                ++a.backOffs;
                a.backOffWaits = 0;
                a.stuckTime = 0.0f;
                a.backUp = 3.5f;
                a.workingFree = true;
                std::printf("[traffic] %s %u stuck behind car %x at %.1f %.1f: backing off to go round (%s)\n", a.unit ? "unit" : "car",
                            a.id, a.waitOn, double(pos.x), double(pos.y), why);
            }
        }
    }
    if (a.workingFree && a.backUp > 0.0f) {
        // At a crawl (the pedals hold it under 1.2 m/s), and it stops short of anything behind: a metre from a car,
        // three from a parked work truck (roomBehind counts its two extra).
        a.backUp -= dt;
        if (roomBehind() < 1.0f)
            a.backUp = 0.0f;
        if (a.backUp <= 0.0f) {
            a.backUp = 0.0f;
            a.workingFree = false;
            if (sideClear())
                a.overtake = 7.0f; // (now round it)
            a.stillTime = 0.0f;
        }
    }
    // Lights and siren out of sight, creeping behind a car that's pulling over (or a line of
    // them): it goes round them, as it would on the wrong side of the road.
    const bool crawling = a.unit && !a.car && a.orders.siren && speed < 3.0f && blocker && !blocker->player && !blocker->person &&
                          obstacleStop - front < 15.0f;
    a.crawlTime = crawling ? a.crawlTime + dt : 0.0f;
    if (a.crawlTime > 3.0f) {
        a.squeeze = 6.0f;
        a.crawlTime = 0.0f;
    }
    // An emergency vehicle out of sight, stuck in a jam: it gets through somehow.
    if (a.unit && !a.car && a.blockedTime > (a.orders.siren ? 2.5f : 10.0f)) {
        a.squeeze = 6.0f;
        a.blockedTime = 0.0f;
    }
    if ((a.blockedTime > 2.0f || threat) && a.hornCooldown <= 0.0f && (threat || (blocker ? blocker->player : true))) {
        m_horns.push_back({a.position, threat ? 1.4f : rng.range(0.25f, 0.7f), rng.range(0.9f, 1.15f)});
        a.hornCooldown = threat ? 3.0f : rng.range(2.5f, 5.0f);
    }

    // Dodge sideways from a threat (within reason: there are parked cars).
    a.overtake = std::max(0.0f, a.overtake - dt);
    a.sirenWait = yieldToSiren ? a.sirenWait + dt : 0.0f;
    if (yieldToSiren && a.overtake <= 0.0f && !clearingWay) {
        target = std::min(target, yieldSide > 0.9f ? 2.0f : 4.0f);
        a.swerve += (1.5f * yieldSide - a.swerve) * std::min(1.0f, dt * 1.5f);
    } else if (threat) {
        a.swerve = std::clamp(-threatSide, -1.0f, 1.0f) * 1.8f + (threatSide == 0.0f ? 1.8f : 0.0f);
    } else if (a.overtake > 0.0f) {
        a.swerve += (-3.4f - a.swerve) * std::min(1.0f, dt * 1.6f);
        target = std::min(target, siren ? 12.0f : 6.0f);
    } else if (pullOver > 0.0f) {
        a.swerve += (pullOver - a.swerve) * std::min(1.0f, dt * 2.0f);
    } else {
        a.swerve *= std::exp(-dt * 0.8f);
    }

    a.braking = target < speed - 0.3f;

    if (!a.car) {
        // A ghost: just move along the lane.
        const float accel = target > a.speed ? (siren ? 3.2f : 2.2f) : -std::min(firmBrake * 1.4f, (a.speed - target) * 3.0f + 1.0f);
        a.speed = std::max(0.0f, a.speed + accel * dt);
        if (a.speed > target && accel > 0.0f)
            a.speed = target;
        a.s += a.speed * dt;
        while (a.s > a.pathS.back() && !a.deadEnd)
            if (!advanceRoute(w, a, a.driverSeed + uint32_t(legacyBlock(a.lx) * 31 + legacyBlock(a.lz))))
                break;
        glm::vec2 tan{0.0f, 1.0f};
        glm::vec2 p = pointAt(a, a.s, &tan);
        if (a.unit)
            p += rightOf(tan) * a.swerve;
        a.position = {p.x, streets::roadHeight(w, p), p.y};
        a.yaw = yawOf(tan);
        return;
    }

    // --- A physics car: the pedals and the wheel ---
    DriverInput& in = a.car->aiInput;
    in = {};
    const float err = target - speed;
    if (target < 0.25f && speed < 1.2f) {
        in.handbrake = true; // stopped: hold it there (the brake pedal would back up)
    } else if (err > 0.0f) {
        // Easy on the pedal on snow and ice, or the wheels just spin.
        in.throttle = std::clamp(err * 0.35f + 0.12f, 0.0f, 0.3f + 0.7f * wc.braking);
    } else if (err < -0.4f && speed > 1.0f) {
        in.brake = std::clamp(-err * 0.28f, 0.05f, 0.35f + 0.65f * wc.braking);
        if (threat)
            in.brake = 1.0f;
    }
    // Pure pursuit: aim at a point ahead on the lane.
    float look = std::clamp(4.5f + speed * 0.55f, 5.5f, 16.0f);
    glm::vec2 tan{0.0f, 1.0f};
    glm::vec2 aim = pointAt(a, a.s + look, &tan);
    aim += rightOf(tan) * a.swerve;
    if (a.orders.chase && a.orders.steer) {
        steerCar(a, pos, speed, a.orders.steerAt, std::max(glm::length(a.orders.steerAt - pos), 4.0f), a.orders.steerSpeed);
        return;
    }
    if (a.orders.chase) {
        // A chase, close up: straight at where the target is going, as fast as it takes.
        const glm::vec2 lead = a.orders.destination + a.orders.targetVelocity * 0.7f;
        const float dist = glm::length(lead - pos);
        if (dist < 45.0f) {
            aim = lead;
            look = std::max(dist, 4.0f);
            const float want = glm::length(a.orders.targetVelocity) + (dist - 9.0f) * 0.7f;
            const float e = std::clamp(want, 0.0f, 40.0f) - speed;
            in = {};
            if (e > 0.0f)
                in.throttle = std::clamp(e * 0.25f + 0.2f, 0.0f, 1.0f);
            else if (speed > 1.5f)
                in.brake = std::clamp(-e * 0.2f, 0.05f, 1.0f);
            else if (dist < 9.0f)
                in.handbrake = true;
        }
    }
    const glm::vec3 local = glm::inverse(a.car->current.rotation) * glm::vec3(aim.x - pos.x, 0.0f, aim.y - pos.y);
    const float alpha = std::atan2(local.x, std::max(local.z, 0.1f)); // + = to the car's left
    const VehicleSettings& vsSet = a.car->vehicle->settings();
    const float steerAngle = std::atan(2.0f * vsSet.wheelbase * std::sin(alpha) / look);
    const float maxSteer = vsSet.maxSteerDegrees * kPi / 180.0f;
    // The wheel turns less at speed (Vehicle::drive): ask for a bit more to get the angle we want.
    in.steer = std::clamp(-steerAngle / maxSteer * (1.0f + std::abs(speed) / 28.0f), -1.0f, 1.0f);
    if (a.orders.chase) {
        // Nose against a kerb, a wall or a wreck while the suspect gets away: back off with the
        // wheel the other way (which swings the nose toward them), then go again.
        a.noseIn = in.throttle > 0.3f && std::abs(speed) < 0.7f ? a.noseIn + dt : 0.0f;
        if (a.noseIn > 0.8f) {
            a.noseIn = 0.0f;
            a.backUp = 1.9f;
        }
        if (a.backUp > 0.0f) {
            a.backUp -= dt;
            const float way = in.steer > 0.05f ? -1.0f : in.steer < -0.05f ? 1.0f : 0.0f;
            in = {};
            in.brake = 0.8f; // (held at a stop, the brake pedal backs the car up)
            in.steer = way;
        }
    } else if (a.workingFree && a.backUp > 0.0f) {
        // Backing off the car in front, the wheel turned so the nose swings out toward the side it'll pass on, at a
        // crawl: the brake pedal backs it up (held at a stop), the throttle checks it once it's going back faster
        // than 1.2 m/s. (Unchecked, a car once backed 15 m into a crew's parked pickup at 27 km/h.)
        in = {};
        if (speed < -1.2f)
            in.throttle = 0.5f;
        else if (speed > -0.8f)
            in.brake = 0.35f;
        in.steer = 0.5f;
    } else {
        a.noseIn = a.backUp = 0.0f;
        a.workingFree = false;
    }
    (void)wrapAngle;
}

void TrafficSystem::afterPhysics()
{
    // Physics cars are read back at the start of the next drive() call.
}

} // namespace sandbox
