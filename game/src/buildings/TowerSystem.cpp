#include "buildings/TowerSystem.h"

#include "Player.h"
#include "Pedestrians.h"
#include "Simulation.h"
#include "motion/Activities.h"
#include "World.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::buildings {

namespace {

constexpr float kWall = 0.06f;      // car walls
constexpr float kLanding = 0.15f;   // landing door depth (the shaft wall's)
constexpr float kSkipSeconds = 0.9f;

JPH::RefConst<JPH::Shape> box(const glm::vec3& half)
{
    return new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.01f);
}

// The car: floor, roof, back and side walls, and the front wall either side of the doors.
// Local frame: origin at the middle of the car's floor (top surface), doors toward +Z * side.
JPH::RefConst<JPH::Shape> cabShape(const TowerLayout& L, float side)
{
    const float w = L.cabWidth * 0.5f, d = L.cabDepth * 0.5f, h = L.cabHeight;
    const float jamb = (L.cabWidth - L.doorWidth) * 0.5f;
    JPH::StaticCompoundShapeSettings s;
    auto add = [&](glm::vec3 c, glm::vec3 half) {
        s.AddShape(JPH::Vec3(c.x, c.y, c.z * side), JPH::Quat::sIdentity(), box(half));
    };
    add({0.0f, -0.08f, 0.0f}, {w, 0.08f, d});                             // floor
    // The sill: an aluminium strip out from under the doors across the running gap to the
    // landing's sill (2 cm left between them, as a real car's), so no foot drops in the gap.
    add({0.0f, -0.03f, d + 0.05f}, {L.doorWidth * 0.5f + 0.1f, 0.03f, 0.05f});
    add({0.0f, h + 0.05f, 0.0f}, {w, 0.05f, d});                          // roof
    add({0.0f, h * 0.5f, -d + kWall * 0.5f}, {w, h * 0.5f, kWall * 0.5f}); // back
    add({-w + kWall * 0.5f, h * 0.5f, 0.0f}, {kWall * 0.5f, h * 0.5f, d}); // sides
    add({w - kWall * 0.5f, h * 0.5f, 0.0f}, {kWall * 0.5f, h * 0.5f, d});
    add({-w + jamb * 0.5f, h * 0.5f, d - kWall * 0.5f}, {jamb * 0.5f, h * 0.5f, kWall * 0.5f}); // front jambs
    add({w - jamb * 0.5f, h * 0.5f, d - kWall * 0.5f}, {jamb * 0.5f, h * 0.5f, kWall * 0.5f});
    add({0.0f, (L.doorHeight + h) * 0.5f, d - kWall * 0.5f}, {L.doorWidth * 0.5f, (h - L.doorHeight) * 0.5f, kWall * 0.5f});
    return s.Create().Get();
}

// The car's front face, along the shaft's side (relative to the car's middle).
float cabFront(const TowerLayout& L) { return L.cabDepth * 0.5f; }
// The landing doors' plane: in the shaft wall, 0.27 m in front of the car's face.
float landingPlane(const TowerLayout& L) { return L.cabDepth * 0.5f + 0.12f + kLanding * 0.5f; }

} // namespace

TowerSystem::TowerSystem(const World& world, redline::physics::PhysicsWorld& physics, const TowerLayout* layout)
    : m_world(world), m_physics(physics)
{
    if (!layout || layout->banks.empty())
        return;
    m_layout = layout;
    const TowerLayout& L = *m_layout;
    for (const BankSpec& b : L.banks) {
        std::vector<ElevatorStop> stops;
        for (size_t i = 0; i < b.floors.size(); ++i) {
            ElevatorStop st;
            st.y = i < b.heights.size() ? L.frame.base + b.heights[i] : L.frame.floorY(b.floors[i]);
            st.label = i < b.labels.size() ? b.labels[i] : std::to_string(b.floors[i]);
            st.floor = b.floors[i] == 1 ? "L" : b.floors[i] < 0 ? "LL" + std::to_string(-b.floors[i]) : std::to_string(b.floors[i]);
            stops.push_back(st);
        }
        m_banks.emplace_back(b.name, stops, b.cars, b.motion);
    }
    for (const ShaftSpec& spec : L.shafts) {
        Shaft s;
        s.spec = spec;
        const glm::vec3 f = cabFloor(s);
        s.cab = physics.addKinematic(cabShape(L, spec.doorSide), f);
        const glm::vec3 leafHalf{L.doorWidth * 0.25f, L.doorHeight * 0.5f, 0.025f};
        s.leafL = physics.addKinematic(box(leafHalf), f);
        s.leafR = physics.addKinematic(box(leafHalf), f);
        const glm::vec3 landHalf{L.doorWidth * 0.25f, L.doorHeight * 0.5f, kLanding * 0.5f - 0.01f};
        for (const ElevatorStop& st : m_banks[size_t(spec.bank)].stops()) {
            const glm::vec3 p{spec.centre.x, st.y + L.doorHeight * 0.5f, spec.centre.y + spec.doorSide * landingPlane(L)};
            s.landings.push_back({physics.addKinematic(box(landHalf), p), physics.addKinematic(box(landHalf), p)});
        }
        m_shafts.push_back(std::move(s));
    }
    moveBodies(0.0f);
}

TowerSystem::~TowerSystem()
{
    for (Shaft& s : m_shafts) {
        m_physics.removeAndDestroy(s.cab);
        m_physics.removeAndDestroy(s.leafL);
        m_physics.removeAndDestroy(s.leafR);
        for (auto& l : s.landings) {
            m_physics.removeAndDestroy(l.first);
            m_physics.removeAndDestroy(l.second);
        }
    }
}

int TowerSystem::shaftOf(int bank, int car) const
{
    for (size_t i = 0; i < m_shafts.size(); ++i)
        if (m_shafts[i].spec.bank == bank && m_shafts[i].spec.car == car)
            return int(i);
    return -1;
}

glm::vec3 TowerSystem::cabFloor(const Shaft& s) const
{
    const ElevatorCar& c = m_banks[size_t(s.spec.bank)].car(s.spec.car);
    return {s.spec.centre.x, c.y, s.spec.centre.y};
}

CabPose TowerSystem::cab(int shaft) const
{
    const Shaft& s = m_shafts[size_t(shaft)];
    CabPose p;
    p.floor = cabFloor(s);
    p.doorSide = s.spec.doorSide;
    p.door = m_banks[size_t(s.spec.bank)].car(s.spec.car).door;
    p.bank = s.spec.bank;
    p.car = s.spec.car;
    return p;
}

float TowerSystem::landingDoor(int shaft, int stop) const
{
    const Shaft& s = m_shafts[size_t(shaft)];
    const ElevatorBank& b = m_banks[size_t(s.spec.bank)];
    const ElevatorCar& c = b.car(s.spec.car);
    return (c.state != CarState::Moving && c.at == stop && b.levelAt(s.spec.car, stop)) ? c.door : 0.0f;
}

void TowerSystem::moveBodies(float dt)
{
    const TowerLayout& L = *m_layout;
    const glm::quat id(1, 0, 0, 0);
    for (size_t i = 0; i < m_shafts.size(); ++i) {
        const Shaft& s = m_shafts[i];
        const float side = s.spec.doorSide;
        const glm::vec3 f = cabFloor(s);
        m_physics.moveKinematic(s.cab, f, id, dt);
        // The car's doors: two leaves meeting in the middle, sliding out behind the jambs.
        const CabPose pose = cab(int(i));
        const float slide = pose.door * L.doorWidth * 0.5f;
        const float leafZ = f.z + side * (cabFront(L) - kWall - 0.03f);
        const float y = f.y + L.doorHeight * 0.5f;
        m_physics.moveKinematic(s.leafL, {f.x - L.doorWidth * 0.25f - slide, y, leafZ}, id, dt);
        m_physics.moveKinematic(s.leafR, {f.x + L.doorWidth * 0.25f + slide, y, leafZ}, id, dt);
        const ElevatorBank& b = m_banks[size_t(s.spec.bank)];
        for (size_t k = 0; k < s.landings.size(); ++k) {
            const float open = landingDoor(int(i), int(k)) * L.doorWidth * 0.5f;
            const float ly = b.stops()[k].y + L.doorHeight * 0.5f, lz = s.spec.centre.y + side * landingPlane(L);
            m_physics.moveKinematic(s.landings[k].first, {f.x - L.doorWidth * 0.25f - open, ly, lz}, id, dt);
            m_physics.moveKinematic(s.landings[k].second, {f.x + L.doorWidth * 0.25f + open, ly, lz}, id, dt);
        }
    }
}

void TowerSystem::step(float dt)
{
    if (!present())
        return;
    for (ElevatorBank& b : m_banks)
        b.update(dt);
    moveBodies(dt);
}

void TowerSystem::placeCarAt(int shaft, int stop)
{
    if (shaft < 0 || shaft >= int(m_shafts.size()))
        return;
    const Shaft& s = m_shafts[size_t(shaft)];
    ElevatorBank& b = m_banks[size_t(s.spec.bank)];
    ElevatorCar& c = b.car(s.spec.car);
    c.y = b.stops()[size_t(stop)].y;
    c.v = c.a = 0.0f;
    c.at = stop;
    c.target = -1;
    std::fill(c.calls.begin(), c.calls.end(), 0);
    c.state = CarState::Open;
    c.door = 1.0f;
    c.openFor = 0.0f;
    moveBodies(0.0f);
}

void TowerSystem::update(Player& player, const TowerInput& in, float dt)
{
    m_prompt.clear();
    m_status.clear();
    m_progress = -1.0f;
    if (!present())
        return;
    const TowerLayout& L = *m_layout;
    const glm::vec3 feet = player.feet();
    const glm::vec2 d2{feet.x - L.frame.centre.x, feet.z - L.frame.centre.y};
    const bool onFoot = player.state() == Player::State::OnFoot;
    if (!onFoot || std::abs(d2.x) > L.halfExtent.x + 4.0f || std::abs(d2.y) > L.halfExtent.y + 4.0f || feet.y < L.frame.base - 12.0f) { // (Sentinel's Skydeck express starts 10 m down, LL2)
        m_riding = -1;
        return;
    }

    // In a car?
    int inCab = -1;
    for (size_t i = 0; i < m_shafts.size(); ++i) {
        const glm::vec3 f = cabFloor(m_shafts[i]);
        const glm::vec3 r = feet - f;
        if (std::abs(r.x) < L.cabWidth * 0.5f && std::abs(r.z) < L.cabDepth * 0.5f && r.y > -0.6f && r.y < 1.2f) {
            inCab = int(i);
            break;
        }
    }
    if (inCab != m_riding) {
        m_riding = inCab;
        m_choice = -1;
        m_skipHeld = 0.0f;
    }

    if (m_riding >= 0) {
        const Shaft& s = m_shafts[size_t(m_riding)];
        ElevatorBank& b = m_banks[size_t(s.spec.bank)];
        ElevatorCar& c = b.car(s.spec.car);
        const int n = int(b.stops().size());
        // Someone standing in the doorway keeps the doors open.
        const glm::vec3 r = feet - cabFloor(s);
        b.holdDoors(s.spec.car, c.state != CarState::Moving && r.z * s.spec.doorSide > L.cabDepth * 0.5f - 0.45f);
        // The display: where it is, which way, how fast.
        const int near = b.stopNear(c.y);
        const int floorNow = std::max(1, int(std::lround((c.y - L.frame.base) / L.floorHeight)) + 1);
        char line[160];
        if (c.state == CarState::Moving) {
            const char* arrow = c.v > 0.0f ? "UP" : "DOWN";
            std::snprintf(line, sizeof line, "%s   %s  %d   %.1f m/s   %.0f m", b.name().c_str(), arrow, floorNow, std::abs(c.v),
                          c.y - L.frame.base);
            m_status = line;
            // Hold E to skip the ride.
            if (in.interactHeld && c.target >= 0) {
                m_skipHeld += dt;
                m_prompt = "Hold E  Skip the ride";
                m_progress = std::clamp(m_skipHeld / kSkipSeconds, 0.0f, 1.0f);
                if (m_skipHeld >= kSkipSeconds) {
                    const float before = c.y;
                    b.arriveNow(s.spec.car);
                    moveBodies(0.0f);
                    player.teleport(feet + glm::vec3(0.0f, c.y - before + 0.02f, 0.0f), player.yaw());
                    m_skipHeld = 0.0f;
                }
            } else {
                m_skipHeld = 0.0f;
                m_prompt = "Hold E  Skip the ride";
            }
            return;
        }
        m_skipHeld = 0.0f;
        // Stopped: the floor panel.
        if (m_choice < 0 || m_choice >= n) {
            m_choice = (near + 1) % n;
            // Up from the bottom by default; down from the top.
            if (near == n - 1)
                m_choice = 0;
        }
        if (in.browse != 0)
            m_choice = (m_choice + in.browse + n) % n;
        if (m_choice == near && n > 1 && in.browse == 0)
            m_choice = (near + 1) % n;
        std::snprintf(line, sizeof line, "%s   at %s", b.name().c_str(), b.stops()[size_t(near)].label.c_str());
        m_status = line;
        std::snprintf(line, sizeof line, "N / M  %s     E  Go", b.stops()[size_t(m_choice)].label.c_str());
        m_prompt = line;
        if (in.interact && m_choice != near)
            b.press(s.spec.car, m_choice);
        return;
    }

    // At a landing: the call button.
    float best = 2.2f;
    int bestShaft = -1, bestStop = -1;
    for (size_t i = 0; i < m_shafts.size(); ++i) {
        const Shaft& s = m_shafts[i];
        const ElevatorBank& b = m_banks[size_t(s.spec.bank)];
        for (size_t k = 0; k < b.stops().size(); ++k) {
            if (std::abs(feet.y - b.stops()[k].y) > 1.2f)
                continue;
            const glm::vec2 door{s.spec.centre.x, s.spec.centre.y + s.spec.doorSide * (landingPlane(L) + 0.4f)};
            const float d = glm::length(glm::vec2(feet.x, feet.z) - door);
            if (d < best) {
                best = d;
                bestShaft = int(i);
                bestStop = int(k);
            }
        }
    }
    if (bestShaft < 0)
        return;
    const Shaft& s = m_shafts[size_t(bestShaft)];
    ElevatorBank& b = m_banks[size_t(s.spec.bank)];
    if (landingDoor(bestShaft, bestStop) > 0.6f)
        return; // the doors are open: just walk in
    bool coming = false;
    for (int c = 0; c < b.carCount(); ++c)
        coming = coming || b.car(c).calls[size_t(bestStop)] != 0;
    char line[160];
    std::snprintf(line, sizeof line, coming ? "%s  -  on its way" : "E  Call the elevator  (%s)", b.name().c_str());
    m_prompt = line;
    if (in.interact && !coming)
        b.callAt(bestStop);
}

void TowerSystem::updateVisitors(Simulation& sim)
{
    if (!present() || m_layout->visitors.empty())
        return;
    PedestrianSystem& peds = sim.pedestrians();
    const glm::vec3 me = sim.player().feet();
    float nearest = 1e9f;
    for (const TowerLayout::Visitor& v : m_layout->visitors)
        nearest = std::min(nearest, glm::length(v.post.feet - me));
    if (!m_visitorsHere && nearest < 70.0f && sim.pedestriansEnabled) {
        m_visitorIds.clear();
        for (const TowerLayout::Visitor& v : m_layout->visitors) {
            const uint32_t id = peds.spawnStaff(v.post.feet, v.post.yaw, v.post.look, v.post.seat);
            if (Pedestrian* p = peds.find(id); p && v.activity != 0) {
                p->activity = motion::Activity(v.activity);
                p->activityFor = 1e6f; // stays at it while you're here
            }
            m_visitorIds.push_back(id);
        }
        m_visitorsHere = true;
    } else if (m_visitorsHere && nearest > 110.0f) {
        for (uint32_t id : m_visitorIds)
            if (id)
                peds.removeStaff(id);
        m_visitorIds.clear();
        m_visitorsHere = false;
    }
}

bool TowerSystem::inRoom(const glm::vec3& p) const
{
    if (!present())
        return false;
    for (const Shaft& s : m_shafts) { // riding a lift car
        const glm::vec3 r = p - cabFloor(s);
        if (std::abs(r.x) < m_layout->cabWidth * 0.5f && std::abs(r.z) < m_layout->cabDepth * 0.5f && r.y > -0.3f &&
            r.y < m_layout->cabHeight)
            return true;
    }
    for (const TowerRoom& r : m_layout->rooms) // (a little below the floor too: feet stand on it)
        if (p.x >= r.box.min.x && p.x <= r.box.max.x && p.z >= r.box.min.z && p.z <= r.box.max.z && p.y >= r.box.min.y - 0.3f &&
            p.y <= r.box.max.y)
            return true;
    return false;
}

void TowerSystem::litRooms(const glm::vec3& near, float reach, std::vector<redline::Bounds>& out, std::vector<glm::vec3>* colours) const
{
    if (!present())
        return;
    // The lift cars first: a car between floors is in no room, and without one it was lit as
    // if out in the sun, the sun's shadow map (far too coarse for a closed shaft) drawing big
    // squares of light that crawled over its floor and walls on the way up.
    const TowerLayout& L = *m_layout;
    // Only the car you're in or stepping into (within 4 m), at most two: with every car within
    // 25 m the lobby's dozens of cars took every indoor slot the renderer has (16, about ten for
    // the towers and places), so the lobby itself dropped out and was lit as outdoors (black
    // ceilings, the outdoor probe in the polished floor) on and off as the cars moved.
    std::vector<std::pair<float, TowerRoom>> list, cars;
    for (const Shaft& s : m_shafts) {
        TowerRoom car;
        const glm::vec3 f = cabFloor(s);
        car.box.include(f - glm::vec3(L.cabWidth * 0.5f + 0.1f, 0.15f, L.cabDepth * 0.5f + 0.1f));
        car.box.include(f + glm::vec3(L.cabWidth * 0.5f + 0.1f, L.cabHeight + 0.1f, L.cabDepth * 0.5f + 0.1f));
        car.light = {0.95f, 0.86f, 0.72f};
        const float d = glm::length(glm::clamp(near, car.box.min, car.box.max) - near);
        if (d < std::min(reach, 4.0f))
            cars.push_back({d - 1000.0f, car}); // ahead of the floors it passes
    }
    std::sort(cars.begin(), cars.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (cars.size() > 2)
        cars.resize(2);
    list = std::move(cars);
    for (const TowerRoom& r : L.rooms) {
        const glm::vec3 c = glm::clamp(near, r.box.min, r.box.max);
        const float d = glm::length(c - near);
        if (d < reach)
            list.push_back({d, r});
    }
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& e : list) {
        out.push_back(e.second.box);
        if (colours)
            colours->push_back(e.second.light);
    }
}

} // namespace sandbox::buildings
