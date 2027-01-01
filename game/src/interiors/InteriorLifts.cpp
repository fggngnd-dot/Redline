#include "interiors/InteriorLifts.h"

#include "Random.h"
#include "Surfaces.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

using redline::Material;

namespace sandbox::interiors {

namespace {

constexpr float kWallHalf = 0.06f;  // a partition's half thickness (InteriorMeshes)
constexpr float kClear = 0.05f;     // between the car and the shaft walls
constexpr float kPanelT = 0.04f;    // a door panel's thickness

// A low-rise traction lift: gentler than the tower's express cars.
buildings::ElevatorMotion liftMotion()
{
    buildings::ElevatorMotion m;
    m.maxSpeed = 1.75f;
    m.accel = 0.8f;
    m.jerk = 1.0f;
    m.doorTime = 1.4f;
    m.dwell = 6.0f;
    return m;
}

JPH::BodyID bodyId(uint32_t v) { return JPH::BodyID(v); }

glm::quat basisQuat(const glm::vec3& x, const glm::vec3& z) { return glm::quat_cast(glm::mat3(x, glm::vec3(0, 1, 0), z)); }

} // namespace

LiftSet::~LiftSet()
{
    for (auto& l : m_lifts)
        dropBodies(*l);
}

void LiftSet::setPhysics(redline::physics::PhysicsWorld* physics)
{
    for (auto& l : m_lifts)
        dropBodies(*l);
    m_physics = physics;
}

void LiftSet::dropBodies(Lift& l)
{
    if (!m_physics)
        return;
    if (l.hasBody)
        m_physics->removeAndDestroy(bodyId(l.floorBody));
    l.hasBody = false;
    for (Landing& g : l.landings) {
        if (g.hasBodies) {
            m_physics->removeAndDestroy(bodyId(g.left));
            m_physics->removeAndDestroy(bodyId(g.right));
        }
        g.hasBodies = false;
    }
}

void LiftSet::sync(const std::vector<const PlacedPlan*>& buildings)
{
    for (auto& l : m_lifts)
        l->seen = false;
    for (const PlacedPlan* pp : buildings) {
        const FloorPlan& p = pp->plan;
        const Frame& fr = pp->frame;
        for (size_t li = 0; li < p.lifts.size(); ++li) {
            const uint64_t key = hashOf(pp->lotSeed, 0x11F7, li);
            auto have = std::find_if(m_lifts.begin(), m_lifts.end(), [&](const auto& l) { return l->key == key; });
            if (have != m_lifts.end()) {
                (*have)->seen = true;
                continue;
            }
            const interiors::Lift& spec = p.lifts[li];
            const Rect& sh = spec.shaft;
            const glm::vec2 sc = sh.centre();
            auto lift = std::make_unique<Lift>();
            lift->key = key;
            lift->seen = true;
            std::vector<buildings::ElevatorStop> stops;
            bool sideSet = false;
            for (int f = spec.fromFloor; f <= spec.toFloor && f < p.floors; ++f) {
                // This floor's shaft room, and the lift doors onto it.
                int shaftRoom = -1;
                for (size_t r = 0; r < p.rooms.size(); ++r) {
                    const Room& rm = p.rooms[r];
                    if (rm.floor == f && rm.kind == RoomKind::LiftShaft && std::abs(rm.r.centre().x - sc.x) < 0.05f &&
                        std::abs(rm.r.centre().y - sc.y) < 0.05f) {
                        shaftRoom = int(r);
                        break;
                    }
                }
                if (shaftRoom < 0)
                    continue;
                const Door* door = nullptr;
                for (const Door& d : p.doors)
                    if (d.floor == f && d.kind == DoorKind::Lift && (d.a == shaftRoom || d.b == shaftRoom)) {
                        door = &d;
                        break;
                    }
                if (!door)
                    continue;
                const float y = p.floorY(f);
                const glm::vec2 dc = door->centre();
                if (!sideSet) {
                    // The car faces its doors; x runs across it (a right-handed frame, like the kit's).
                    const glm::vec2 out = door->alongU ? glm::vec2(0.0f, dc.y > sc.y ? 1.0f : -1.0f)
                                                       : glm::vec2(dc.x > sc.x ? 1.0f : -1.0f, 0.0f);
                    lift->z = glm::normalize(fr.dir(out.x, out.y));
                    lift->x = glm::vec3(lift->z.z, 0.0f, -lift->z.x);
                    const float eu = sh.u1 - sh.u0 - 2.0f * (kWallHalf + kClear);
                    const float ev = sh.v1 - sh.v0 - 2.0f * (kWallHalf + kClear);
                    lift->width = door->alongU ? eu : ev;
                    lift->depth = door->alongU ? ev : eu;
                    const glm::vec3 m = fr.P(sc.x, sc.y, 0.0f);
                    lift->middle = {m.x, m.z};
                    lift->doorWidth = door->width() - 0.04f;
                    lift->doorHeight = door->height;
                    const glm::vec3 dw = fr.P(dc.x, dc.y, 0.0f);
                    lift->doorOffset = glm::dot(dw - m, lift->x);
                    lift->height = std::min(2.45f, p.ceilingY(f) - y - 0.05f);
                    sideSet = true;
                }
                Landing g;
                g.centre = fr.P(dc.x, dc.y, y);
                g.width = door->width() - 0.04f;
                g.height = door->height;
                lift->landings.push_back(g);
                buildings::ElevatorStop st;
                st.y = fr.baseY + y;
                st.floor = std::to_string(f + 1); // Chicago counts the ground floor as 1
                st.label = f == 0 ? "1  Lobby" : std::to_string(f + 1);
                stops.push_back(st);
            }
            if (stops.size() < 2)
                continue;
            lift->bank = std::make_unique<buildings::ElevatorBank>("Lift", std::move(stops), 1, liftMotion());
            m_lifts.push_back(std::move(lift));
        }
    }
    for (auto it = m_lifts.begin(); it != m_lifts.end();) {
        if ((*it)->seen) {
            ++it;
            continue;
        }
        if (m_riding >= 0 && m_lifts[size_t(m_riding)].get() == it->get())
            m_riding = -1;
        dropBodies(**it);
        it = m_lifts.erase(it);
    }
    if (m_riding >= int(m_lifts.size()))
        m_riding = -1;
}

float LiftSet::landingOpen(const Lift& l, int stop) const
{
    const buildings::ElevatorCar& c = l.bank->car(0);
    return l.bank->levelAt(0, stop) && c.state != buildings::CarState::Moving ? c.door : 0.0f;
}

void LiftSet::moveBodies(Lift& l, float dt, bool solid)
{
    if (!m_physics)
        return;
    if (!solid) {
        dropBodies(l);
        return;
    }
    const float step = std::max(dt, 1e-3f);
    const glm::quat q = basisQuat(l.x, l.z);
    const float carY = l.bank->car(0).y;
    const glm::vec3 floorAt{l.middle.x, carY - 0.05f, l.middle.y};
    if (!l.hasBody) {
        const JPH::Shape* s = new JPH::BoxShape(JPH::Vec3(l.width * 0.5f, 0.05f, l.depth * 0.5f), 0.01f);
        l.floorBody = m_physics->addKinematic(s, floorAt, q).GetIndexAndSequenceNumber();
        l.hasBody = true;
    } else {
        m_physics->moveKinematic(bodyId(l.floorBody), floorAt, q, step);
    }
    for (size_t k = 0; k < l.landings.size(); ++k) {
        Landing& g = l.landings[k];
        const float open = landingOpen(l, int(k));
        const float half = g.width * 0.25f + 0.02f;
        const glm::vec3 face = g.centre + glm::vec3(0.0f, g.height * 0.5f, 0.0f); // in the wall: open, they slide into it
        const float slide = open * g.width * 0.5f;
        const glm::vec3 a = face - l.x * (g.width * 0.25f + slide), b = face + l.x * (g.width * 0.25f + slide);
        if (!g.hasBodies) {
            const JPH::Vec3 he(half, g.height * 0.5f - 0.01f, kPanelT * 0.5f);
            g.left = m_physics->addKinematic(new JPH::BoxShape(he, 0.005f), a, q).GetIndexAndSequenceNumber();
            g.right = m_physics->addKinematic(new JPH::BoxShape(he, 0.005f), b, q).GetIndexAndSequenceNumber();
            g.hasBodies = true;
        } else {
            m_physics->moveKinematic(bodyId(g.left), a, q, step);
            m_physics->moveKinematic(bodyId(g.right), b, q, step);
        }
    }
}

void LiftSet::step(float dt, const glm::vec3& feet)
{
    for (auto& lp : m_lifts) {
        Lift& l = *lp;
        const glm::vec2 d{feet.x - l.middle.x, feet.z - l.middle.y};
        if (glm::dot(d, d) > kLiveReach * kLiveReach && !m_allLive)
            continue; // (paused: see kLiveReach)
        l.bank->update(dt);
        moveBodies(l, dt, glm::dot(d, d) < kSolidReach * kSolidReach);
    }
}

void LiftSet::update(const glm::vec3& feet, const LiftInput& in)
{
    m_prompt.clear();
    // In a car?
    int inCar = -1;
    for (size_t i = 0; i < m_lifts.size() && inCar < 0; ++i) {
        const Lift& l = *m_lifts[i];
        const glm::vec3 r = feet - glm::vec3(l.middle.x, l.bank->car(0).y, l.middle.y);
        if (std::abs(glm::dot(r, l.x)) < l.width * 0.5f && std::abs(glm::dot(r, l.z)) < l.depth * 0.5f && r.y > -0.6f &&
            r.y < 1.2f)
            inCar = int(i);
    }
    if (inCar != m_riding) {
        m_riding = inCar;
        m_choice = -1;
    }
    char line[160];
    if (m_riding >= 0) {
        Lift& l = *m_lifts[size_t(m_riding)];
        buildings::ElevatorBank& b = *l.bank;
        const buildings::ElevatorCar& c = b.car(0);
        const int n = int(b.stops().size());
        const glm::vec3 r = feet - glm::vec3(l.middle.x, c.y, l.middle.y);
        // Standing in the doorway keeps the doors open (the light curtain).
        b.holdDoors(0, c.state != buildings::CarState::Moving && glm::dot(r, l.z) > l.depth * 0.5f - 0.4f);
        const int near = b.stopNear(c.y);
        if (c.state == buildings::CarState::Moving) {
            std::snprintf(line, sizeof line, "Lift  %s  %s", c.v > 0.0f ? "going up" : "going down",
                          b.stops()[size_t(near)].floor.c_str());
            m_prompt = line;
            return;
        }
        if (m_choice < 0 || m_choice >= n)
            m_choice = near == n - 1 ? 0 : near + 1;
        if (in.browse != 0)
            m_choice = (m_choice + in.browse + n) % n;
        if (m_choice == near && in.browse == 0)
            m_choice = (near + 1) % n;
        std::snprintf(line, sizeof line, "Lift at %s     N / M  %s     E  Go", b.stops()[size_t(near)].floor.c_str(),
                      b.stops()[size_t(m_choice)].label.c_str());
        m_prompt = line;
        if (in.interact && m_choice != near)
            b.press(0, m_choice);
        return;
    }
    // At a landing: the call button.
    float best = 1.8f;
    int bestLift = -1, bestStop = -1;
    for (size_t i = 0; i < m_lifts.size(); ++i) {
        const Lift& l = *m_lifts[i];
        for (size_t k = 0; k < l.landings.size(); ++k) {
            const Landing& g = l.landings[k];
            if (std::abs(feet.y - g.centre.y) > 1.2f)
                continue;
            const glm::vec3 spot = g.centre + l.z * 0.7f;
            const float d = glm::length(glm::vec2(feet.x - spot.x, feet.z - spot.z));
            if (d < best && glm::dot(feet - g.centre, l.z) > 0.0f) {
                best = d;
                bestLift = int(i);
                bestStop = int(k);
            }
        }
    }
    if (bestLift < 0)
        return;
    Lift& l = *m_lifts[size_t(bestLift)];
    if (landingOpen(l, bestStop) > 0.6f)
        return; // open: walk in
    const bool coming = l.bank->car(0).calls[size_t(bestStop)] != 0;
    m_prompt = coming ? "Lift  -  on its way" : "E  Call the lift";
    if (in.interact && !coming)
        l.bank->callAt(bestStop);
}

void LiftSet::parts(const glm::vec3& eye, float reach, std::vector<LiftPart>& out) const
{
    for (const auto& lp : m_lifts) {
        const Lift& l = *lp;
        const glm::mat3 basis(l.x, glm::vec3(0, 1, 0), l.z);
        const buildings::ElevatorCar& c = l.bank->car(0);
        const glm::vec3 carAt{l.middle.x, c.y, l.middle.y};
        const glm::vec3 toCar = carAt - eye;
        if (glm::dot(toCar, toCar) < reach * reach) {
            LiftPart car;
            car.kind = LiftPart::Kind::Car;
            car.size = {l.width, l.height, l.depth};
            car.doorOffset = l.doorOffset;
            car.doorWidth = l.doorWidth;
            car.doorHeight = l.doorHeight;
            car.basis = basis;
            car.position = carAt;
            car.key = hashOf(0xCA7, uint64_t(l.width * 1000.0f), uint64_t(l.depth * 1000.0f), uint64_t(l.height * 1000.0f),
                             uint64_t((l.doorOffset + 5.0f) * 1000.0f), uint64_t(l.doorWidth * 1000.0f));
            out.push_back(car);
            // The car's own doors, just inside its front.
            const float slide = c.door * l.doorWidth * 0.5f;
            const glm::vec3 face = carAt + l.z * (l.depth * 0.5f - kPanelT) + l.x * l.doorOffset +
                                   glm::vec3(0.0f, l.doorHeight * 0.5f, 0.0f);
            for (int s = -1; s <= 1; s += 2) {
                LiftPart d;
                d.size = {l.doorWidth * 0.5f + 0.02f, l.doorHeight - 0.02f, kPanelT * 0.8f};
                d.basis = basis;
                d.position = face + l.x * (float(s) * (l.doorWidth * 0.25f + slide));
                d.key = hashOf(0xD0D, uint64_t(d.size.x * 1000.0f), uint64_t(d.size.y * 1000.0f));
                out.push_back(d);
            }
        }
        for (size_t k = 0; k < l.landings.size(); ++k) {
            const Landing& g = l.landings[k];
            const glm::vec3 to = g.centre - eye;
            if (glm::dot(to, to) > reach * reach)
                continue;
            const float slide = landingOpen(l, int(k)) * g.width * 0.5f;
            const glm::vec3 face = g.centre + glm::vec3(0.0f, g.height * 0.5f, 0.0f); // in the wall: open, they slide into it
            for (int s = -1; s <= 1; s += 2) {
                LiftPart d;
                d.size = {g.width * 0.5f + 0.04f, g.height - 0.02f, kPanelT};
                d.basis = basis;
                d.position = face + l.x * (float(s) * (g.width * 0.25f + slide));
                d.key = hashOf(0xD0E, uint64_t(d.size.x * 1000.0f), uint64_t(d.size.y * 1000.0f));
                out.push_back(d);
            }
        }
    }
}

void LiftSet::litCars(const glm::vec3& near, float reach, std::vector<redline::Bounds>& out) const
{
    for (const auto& lp : m_lifts) {
        const Lift& l = *lp;
        const glm::vec3 at{l.middle.x, l.bank->car(0).y, l.middle.y};
        if (glm::length(at - near) > reach)
            continue;
        redline::Bounds b;
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 c = at + l.x * ((i & 1 ? 0.5f : -0.5f) * l.width) + l.z * ((i & 2 ? 0.5f : -0.5f) * l.depth);
            b.include(c);
            b.include(c + glm::vec3(0.0f, l.height, 0.0f));
        }
        out.push_back(b);
    }
}

int LiftSet::bodyCount() const
{
    int n = 0;
    for (const auto& l : m_lifts) {
        n += l->hasBody ? 1 : 0;
        for (const Landing& g : l->landings)
            n += g.hasBodies ? 2 : 0;
    }
    return n;
}

void LiftSet::callAll(int stop, bool hold)
{
    for (auto& l : m_lifts) {
        if (stop < 0 || stop >= int(l->bank->stops().size()))
            continue;
        if (!hold) {
            l->bank->callAt(stop);
            continue;
        }
        // Straight there, doors wide (as TowerSystem::placeCarAt).
        buildings::ElevatorCar& c = l->bank->car(0);
        c.y = l->bank->stops()[size_t(stop)].y;
        c.v = c.a = 0.0f;
        c.at = stop;
        c.target = -1;
        std::fill(c.calls.begin(), c.calls.end(), 0);
        c.state = buildings::CarState::Open;
        c.door = 1.0f;
        c.openFor = 0.0f;
        l->bank->holdDoors(0, true);
    }
}

float LiftSet::carY(int i) const { return m_lifts[size_t(i)]->bank->car(0).y; }
int LiftSet::carStop(int i) const
{
    const auto& b = *m_lifts[size_t(i)]->bank;
    return b.levelAt(0, b.stopNear(b.car(0).y)) ? b.stopNear(b.car(0).y) : -1;
}
int LiftSet::stopCount(int i) const { return int(m_lifts[size_t(i)]->landings.size()); }
glm::vec3 LiftSet::landingSpot(int i, int stop) const
{
    const Lift& l = *m_lifts[size_t(i)];
    return l.landings[size_t(stop)].centre + l.z * 0.7f;
}
glm::vec3 LiftSet::carMiddle(int i) const
{
    const Lift& l = *m_lifts[size_t(i)];
    return {l.middle.x, l.bank->car(0).y, l.middle.y};
}
float LiftSet::landingDoor(int i, int stop) const { return landingOpen(*m_lifts[size_t(i)], stop); }

redline::MeshData liftPartMesh(const LiftPart& part)
{
    redline::MeshBuilder mb;
    const Surfaces& s = surfaces();
    auto box = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, int tex, Material m) {
        mb.texture = tex;
        mb.box(glm::min(a, b), glm::max(a, b), c, m, false);
        mb.texture = -1;
    };
    const glm::vec3 steel{0.46f, 0.47f, 0.49f}; // brushed stainless (no reflections indoors: keep it mid-grey)
    if (part.kind == LiftPart::Kind::Door) {
        // A brushed steel panel with a darker meeting-edge strip and a kick plate.
        const glm::vec3 h = part.size * 0.5f;
        box(-h, h, steel, -1, Material::Interior);
        box({-h.x, -h.y, -h.z - 0.002f}, {h.x, -h.y + 0.12f, h.z + 0.002f}, steel * 0.7f, -1, Material::Interior);
        return mb.data();
    }
    // The car: built round its floor's middle; x across, y up, z out through the doors.
    const float W = part.size.x, H = part.size.y, D = part.size.z;
    const float hw = W * 0.5f, hd = D * 0.5f, t = 0.03f;
    const glm::vec3 wood{0.55f, 0.38f, 0.24f}, stone{0.32f, 0.3f, 0.29f}, dark{0.12f, 0.12f, 0.13f};
    // Floor: a stone tile with a steel threshold at the doors.
    box({-hw, -0.05f, -hd}, {hw, 0.0f, hd}, stone, s.marble, Material::Interior);
    box({part.doorOffset - part.doorWidth * 0.5f, 0.0f, hd - 0.1f}, {part.doorOffset + part.doorWidth * 0.5f, 0.008f, hd},
        steel, -1, Material::Interior);
    // Walls: wood panels between steel trims, a handrail on three sides.
    box({-hw, 0.0f, -hd}, {hw, H, -hd + t}, wood, s.wood, Material::Interior);
    box({-hw, 0.0f, -hd}, {-hw + t, H, hd}, wood, s.wood, Material::Interior);
    box({hw - t, 0.0f, -hd}, {hw, H, hd}, wood, s.wood, Material::Interior);
    for (float y : {0.12f, H - 0.1f}) {
        box({-hw + t, y - 0.02f, -hd + t}, {hw - t, y + 0.02f, -hd + t + 0.004f}, steel, -1, Material::Interior);
        box({-hw + t, y - 0.02f, -hd + t}, {-hw + t + 0.004f, y + 0.02f, hd}, steel, -1, Material::Interior);
        box({hw - t - 0.004f, y - 0.02f, -hd + t}, {hw - t, y + 0.02f, hd}, steel, -1, Material::Interior);
    }
    const float railY = 0.9f, railOff = 0.06f;
    box({-hw + t + railOff, railY - 0.02f, -hd + t + 0.02f}, {hw - t - railOff, railY + 0.02f, -hd + t + railOff}, steel, -1,
        Material::Interior);
    box({-hw + t + 0.02f, railY - 0.02f, -hd + t + railOff}, {-hw + t + railOff, railY + 0.02f, hd - 0.3f}, steel, -1,
        Material::Interior);
    box({hw - t - railOff, railY - 0.02f, -hd + t + railOff}, {hw - t - 0.02f, railY + 0.02f, hd - 0.3f}, steel, -1,
        Material::Interior);
    // Front: steel returns either side of the doorway, a transom over it.
    const float dl = part.doorOffset - part.doorWidth * 0.5f, dr = part.doorOffset + part.doorWidth * 0.5f;
    if (dl > -hw + 0.01f)
        box({-hw, 0.0f, hd - t}, {dl, H, hd}, steel, -1, Material::Interior);
    if (dr < hw - 0.01f)
        box({dr, 0.0f, hd - t}, {hw, H, hd}, steel, -1, Material::Interior);
    box({dl, part.doorHeight, hd - t}, {dr, H, hd}, steel, -1, Material::Interior);
    // The button panel on the return beside the doors: a column of lit buttons and a floor display.
    const float px = dr < hw - 0.25f ? (dr + hw) * 0.5f : (dl - hw) * 0.5f;
    box({px - 0.09f, 0.85f, hd - t - 0.012f}, {px + 0.09f, 1.45f, hd - t}, dark, -1, Material::Interior);
    for (int i = 0; i < 6; ++i)
        box({px - 0.022f, 0.92f + float(i) * 0.075f, hd - t - 0.02f}, {px + 0.022f, 0.96f + float(i) * 0.075f, hd - t - 0.012f},
            {1.0f, 0.82f, 0.5f}, -1, Material::Emissive);
    box({px - 0.07f, 1.52f, hd - t - 0.012f}, {px + 0.07f, 1.6f, hd - t}, {1.0f, 0.3f, 0.12f}, -1, Material::Emissive);
    // Ceiling: dark panel with a lit diffuser in the middle.
    box({-hw, H, -hd}, {hw, H + 0.04f, hd}, dark, -1, Material::Interior);
    box({-hw * 0.6f, H - 0.012f, -hd * 0.6f}, {hw * 0.6f, H, hd * 0.6f}, {1.0f, 0.93f, 0.82f}, -1, Material::Emissive);
    return mb.data();
}

} // namespace sandbox::interiors
