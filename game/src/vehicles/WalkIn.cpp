#include "vehicles/WalkIn.h"

#include "CarModels.h"
#include "Cars.h"
#include "Player.h"
#include "vehicles/CarFences.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>


namespace {

// A triangle and a box overlap (separating axes: the box's three, the triangle's normal, and the nine edge
// crossings).
bool triangleTouchesBox(glm::vec3 a, glm::vec3 b, glm::vec3 c, const glm::vec3& lo, const glm::vec3& hi)
{
    const glm::vec3 m = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    a -= m;
    b -= m;
    c -= m;
    const glm::vec3 e[3] = {b - a, c - b, a - c};
    auto apart = [&](const glm::vec3& ax) {
        const float pa = glm::dot(a, ax), pb = glm::dot(b, ax), pc = glm::dot(c, ax);
        const float r = h.x * std::abs(ax.x) + h.y * std::abs(ax.y) + h.z * std::abs(ax.z);
        return std::min({pa, pb, pc}) > r || std::max({pa, pb, pc}) < -r;
    };
    for (int k = 0; k < 3; ++k) {
        glm::vec3 ax(0.0f);
        ax[k] = 1.0f;
        if (apart(ax))
            return false;
        for (const glm::vec3& ed : e)
            if (const glm::vec3 x = glm::cross(ax, ed); glm::dot(x, x) > 1e-12f && apart(x))
                return false;
    }
    return !apart(glm::cross(e[0], e[1]));
}

} // namespace

namespace sandbox {

namespace Layers = redline::physics::Layers;
using redline::physics::toJolt;
using redline::physics::toGlm;

namespace {

constexpr float kPi = 3.14159265f;

// Collision groups: the vehicle's own collision shape (0) and whoever rides inside it (1) never meet. Group ids
// clear of the rigs' ("RI", engine/src/physics/Coupling.cpp) and the aircraft's (their own ids, from 1).
constexpr JPH::CollisionGroup::GroupID kGroupBase = 0x57490000u; // "WI"
// A coupling's group (physics/Coupling.cpp) keeps a sub-group for whoever rides inside the tractor or trailer.
constexpr JPH::CollisionGroup::SubGroupID kCoupledRider = redline::physics::kRiderSubGroup;

JPH::GroupFilterTable* groupTable()
{
    static JPH::Ref<JPH::GroupFilterTable> table = [] {
        JPH::Ref<JPH::GroupFilterTable> t = new JPH::GroupFilterTable(2);
        t->DisableCollision(0, 1);
        return t;
    }();
    return table.GetPtr();
}

// Out of the way (a doorway blocker while the door is open, the ramp while it's shut).
const glm::vec3 kAway(0.0f, -500.0f, 0.0f);

glm::mat4 frame(const glm::vec3& p, const glm::quat& q) { return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q); }

} // namespace

WalkIn::WalkIn(redline::physics::PhysicsWorld& physics) : m_physics(physics) {}

WalkIn::~WalkIn() { clear(); }

void WalkIn::clear()
{
    for (auto& [id, c] : m_cabins)
        drop(c);
    m_cabins.clear();
    m_inside = 0;
}

void WalkIn::drop(Cabin& c)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    for (JPH::BodyID* b : {&c.body, &c.door, &c.step})
        if (!b->IsInvalid()) {
            bi.RemoveBody(*b);
            bi.DestroyBody(*b);
            *b = JPH::BodyID();
        }
}

JPH::CollisionGroup WalkIn::riderGroup(uint32_t car)
{
    return JPH::CollisionGroup(groupTable(), JPH::CollisionGroup::GroupID(kGroupBase + car), 1);
}

JPH::BodyID WalkIn::cabinBody(uint32_t car) const
{
    const auto it = m_cabins.find(car);
    return it == m_cabins.end() ? JPH::BodyID() : it->second.body;
}

bool WalkIn::insideBox(const Car& car, const WalkInPlan& plan, const glm::vec3& world, float margin)
{
    const glm::vec3 local = glm::inverse(car.current.rotation) * (world - car.current.position);
    return plan.contains(local, margin);
}

std::shared_future<JPH::RefConst<JPH::Shape>> WalkIn::cabinShape(int model, const CarModelData& md)
{
    Shapes& s = m_shapes[model];
    if (s.cabin.valid() && s.packVersion == md.packVersion)
        return s.cabin;
    s.packVersion = md.packVersion;
    // The light body and its glass, with the doorway and the doors inside cut out: copied, so the worker never
    // reads a mesh the pack loader is letting go of.
    struct Tri {
        glm::vec3 a, b, c;
    };
    auto tris = std::make_shared<std::vector<Tri>>();
    const WalkInPlan& plan = *md.walk;
    auto cut = [&](const glm::vec3& p) {
        // (A little wider than the door itself, the frame's inner lips with it: a doorway only a hand wider
        // than the walker would catch him.)
        const glm::vec3 d(0.06f, 0.0f, 0.06f);
        const glm::vec3 dd = std::abs(plan.doorHi.x - plan.doorLo.x) < std::abs(plan.doorHi.z - plan.doorLo.z) ? d : glm::vec3(d.z, 0.0f, d.x);
        // (And taller: from the top of its ramp, where the door's panel starts higher than its sill, to a head over
        // a low door's frame, which a walker would otherwise have to duck under.)
        const float below = plan.ramp ? std::max(0.0f, plan.doorLo.y - (plan.rampHi.y + 0.02f)) : 0.0f;
        if (glm::all(glm::greaterThan(p, plan.doorLo - dd - glm::vec3(0.0f, below, 0.0f))) &&
            glm::all(glm::lessThan(p, plan.doorHi + dd + glm::vec3(0.0f, 0.45f, 0.0f))))
            return true;
        for (const WalkInPlan::Use& u : plan.uses) {
            if (!u.door)
                continue;
            // (Down to just over the floor it stands on: a bulkhead door's raised sill, a rounded lip a hand high,
            // would stop a walker's feet.)
            float under = plan.floor;
            for (float d : plan.decks)
                if (d <= u.lo.y + 0.05f)
                    under = std::max(under, d);
            const glm::vec3 lo(u.lo.x - 0.03f, std::min(u.lo.y - 0.03f, under + 0.03f), u.lo.z - 0.03f);
            if (glm::all(glm::greaterThan(p, lo)) && glm::all(glm::lessThan(p, u.hi + glm::vec3(0.03f))))
                return true;
        }
        return false;
    };
    // (A door inside, in a thinned body: the bulkhead's faces can run right across its opening. Any face reaching
    // into the opening's middle (the door's box less a hand round its edges, across its thickness) goes.)
    auto acrossInsideDoor = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        for (const WalkInPlan::Use& u : plan.uses) {
            if (!u.door)
                continue;
            const bool alongX = u.hi.x - u.lo.x > u.hi.z - u.lo.z; // (the door's face across the vehicle)
            const glm::vec3 in = alongX ? glm::vec3(0.06f, 0.0f, -0.05f) : glm::vec3(-0.05f, 0.0f, 0.06f);
            const glm::vec3 lo = u.lo + in, hi = u.hi - in;
            // (From just over the floor it stands on: its sill goes too.)
            float under = plan.floor;
            for (float d : plan.decks)
                if (d <= u.lo.y + 0.05f)
                    under = std::max(under, d);
            if (triangleTouchesBox(a, b, c, glm::vec3(lo.x, std::min(u.lo.y + 0.08f, under + 0.03f), lo.z), glm::vec3(hi.x, u.hi.y - 0.06f, hi.z)))
                return true;
        }
        return false;
    };
    // The way in from the door, its width and height, 0.8 m in: all but its treads go (a stairwell's trim and the
    // furniture's edge beside it can stand closer together than a walker's shoulders, a bunk's edge lower than
    // his head).
    const glm::vec3 doorMid = (plan.doorLo + plan.doorHi) * 0.5f;
    const bool sideDoor = std::abs(plan.doorHi.x - plan.doorLo.x) < std::abs(plan.doorHi.z - plan.doorLo.z);
    glm::vec3 wayLo = plan.doorLo, wayHi = plan.doorHi;
    if (sideDoor) {
        if (doorMid.x > 0.0f) wayLo.x -= 0.8f; else wayHi.x += 0.8f;
        wayLo.z -= 0.1f;
        wayHi.z += 0.1f;
    } else {
        if (doorMid.z > 0.0f) wayLo.z -= 0.8f; else wayHi.z += 0.8f;
        wayLo.x -= 0.1f;
        wayHi.x += 0.1f;
    }
    wayLo.y = plan.ramp ? std::min(plan.doorLo.y, plan.rampHi.y) : plan.doorLo.y;
    wayHi.y += 0.6f; // (his head, walking out at the floor's height before the step down)
    // (Inside the skin, a face reaching into the way counts though its middle lies outside it: a bunk's
    // underside, a cabinet's side. The skin round the door counts only by its middle.)
    const float inward = sideDoor ? (doorMid.x > 0.0f ? -1.0f : 1.0f) : (doorMid.z > 0.0f ? -1.0f : 1.0f);
    const float innerFace = sideDoor ? (doorMid.x > 0.0f ? plan.doorLo.x : plan.doorHi.x) : (doorMid.z > 0.0f ? plan.doorLo.z : plan.doorHi.z);
    auto walkway = [&](const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const bool within = glm::all(glm::greaterThan(p, wayLo)) && glm::all(glm::lessThan(p, wayHi));
        // (Over the door the skin may go too: a roof's curved edge, in long strips, lower than his head there.)
        const bool insideSkin = ((sideDoor ? p.x : p.z) - innerFace) * inward > 0.03f || p.y > plan.doorHi.y;
        const glm::vec3 tlo = glm::min(a, glm::min(b, c)), thi = glm::max(a, glm::max(b, c));
        const bool reaches = insideSkin && glm::all(glm::lessThan(tlo, wayHi)) && glm::all(glm::greaterThan(thi, wayLo));
        if (!within && !reaches)
            return false;
        const glm::vec3 n = glm::cross(b - a, c - a);
        // (Treads stay: upward faces up to the floor. Above it everything goes: a handle's top at his hip, a
        // cab-over bunk's base over the stairwell, often a single sheet facing up.)
        return n.y < 0.6f * glm::length(n) || p.y > plan.floor + 0.2f;
    };
    // A long face across the doorway (a rub strip drawn straight past the door): where it meets the door's middle
    // plane falls inside the opening.
    auto acrossPlane = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float plane) {
        const int ax = sideDoor ? 0 : 2, u = sideDoor ? 2 : 0;
        const glm::vec3 v[3] = {a, b, c};
        glm::vec2 hit[2];
        int n = 0;
        for (int i = 0; i < 3 && n < 2; ++i) {
            const glm::vec3 &p = v[i], &q = v[(i + 1) % 3];
            const float dp = p[ax] - plane, dq = q[ax] - plane;
            if ((dp < 0.0f) == (dq < 0.0f) || dp == dq)
                continue;
            const glm::vec3 x = p + (q - p) * (dp / (dp - dq));
            hit[n++] = glm::vec2(x[u], x.y);
        }
        if (n < 2)
            return false;
        const glm::vec2 olo(plan.doorLo[u] + 0.03f, plan.doorLo.y + 0.03f), ohi(plan.doorHi[u] - 0.03f, plan.doorHi.y - 0.03f);
        // (The segment's box against the opening, then its middle inside it: enough for strips and rails.)
        const glm::vec2 slo = glm::min(hit[0], hit[1]), shi = glm::max(hit[0], hit[1]);
        if (glm::any(glm::greaterThan(slo, ohi)) || glm::any(glm::lessThan(shi, olo)))
            return false;
        const glm::vec2 m = glm::clamp((hit[0] + hit[1]) * 0.5f, olo, ohi);
        const glm::vec2 d = hit[1] - hit[0];
        const float t = glm::dot(d, d) > 1e-8f ? glm::clamp(glm::dot(m - hit[0], d) / glm::dot(d, d), 0.0f, 1.0f) : 0.0f;
        const glm::vec2 near = hit[0] + d * t;
        return glm::all(glm::greaterThanEqual(near, olo)) && glm::all(glm::lessThanEqual(near, ohi));
    };
    // A face lying flat in the door's own thickness (a strip's outer face): seen face on, it covers part of the
    // opening (2D separating axes: the opening's two and the face's three edge normals).
    auto flatOverDoor = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const int u = sideDoor ? 2 : 0;
        const glm::vec2 t[3] = {{a[u], a.y}, {b[u], b.y}, {c[u], c.y}};
        const glm::vec2 olo(plan.doorLo[u] + 0.03f, plan.doorLo.y + 0.03f), ohi(plan.doorHi[u] - 0.03f, plan.doorHi.y - 0.03f);
        const glm::vec2 r[4] = {olo, {ohi.x, olo.y}, ohi, {olo.x, ohi.y}};
        auto apart = [&](const glm::vec2& axis) {
            float t0 = 1e9f, t1 = -1e9f, r0 = 1e9f, r1 = -1e9f;
            for (const glm::vec2& p : t) { t0 = std::min(t0, glm::dot(p, axis)); t1 = std::max(t1, glm::dot(p, axis)); }
            for (const glm::vec2& p : r) { r0 = std::min(r0, glm::dot(p, axis)); r1 = std::max(r1, glm::dot(p, axis)); }
            return t1 < r0 || r1 < t0;
        };
        if (apart({1.0f, 0.0f}) || apart({0.0f, 1.0f}))
            return false;
        for (int i = 0; i < 3; ++i) {
            const glm::vec2 e = t[(i + 1) % 3] - t[i];
            if (glm::dot(e, e) > 1e-10f && apart({-e.y, e.x}))
                return false;
        }
        return true;
    };
    // (Through its whole thickness: a strip a hand thick sits anywhere in it.)
    auto acrossDoor = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const int ax = sideDoor ? 0 : 2;
        const glm::vec3 tlo = glm::min(a, glm::min(b, c)), thi = glm::max(a, glm::max(b, c));
        if (glm::any(glm::greaterThan(tlo, plan.doorHi + glm::vec3(0.06f))) || glm::any(glm::lessThan(thi, plan.doorLo - glm::vec3(0.06f))))
            return false;
        if (thi[ax] - tlo[ax] < 0.004f)
            return flatOverDoor(a, b, c);
        const float from = std::max(tlo[ax], plan.doorLo[ax] - 0.06f), to = std::min(thi[ax], plan.doorHi[ax] + 0.06f);
        for (float x = from; x <= to; x += 0.005f)
            if (acrossPlane(a, b, c, x))
                return true;
        return false;
    };
    const glm::vec3 lo = plan.lo - glm::vec3(0.25f, 0.0f, 0.25f), hi = plan.hi + glm::vec3(0.25f, 0.4f, 0.25f);
    // The body, its glass, and the pieces cut out of the body that never move (a slide-out room's sofa and
    // kitchen ride on it shut: lp1 pieces whose part is Fixed).
    std::vector<const redline::MeshData*> meshes{&md.body, &md.glass};
    // (A folding camper's roof and tents too: on its camp control, set up as they're built; it's only walked set up.)
    for (const CarModelData::LightPiece& lp : md.lightPieces)
        if (lp.level == 1 && (lp.part < 0 || size_t(lp.part) >= md.parts.size() || md.parts[size_t(lp.part)].driver == PieceDriver::Fixed ||
                              (plan.camp && md.parts[size_t(lp.part)].driver == PieceDriver::Work)))
            meshes.push_back(&lp.mesh);
    for (const redline::MeshData* m : meshes)
        for (size_t i = 0; i + 2 < m->indices.size(); i += 3) {
            const glm::vec3 a = m->vertices[m->indices[i]].position + m->origin;
            const glm::vec3 b = m->vertices[m->indices[i + 1]].position + m->origin;
            const glm::vec3 c = m->vertices[m->indices[i + 2]].position + m->origin;
            const glm::vec3 mid = (a + b + c) / 3.0f;
            if (glm::all(glm::greaterThan(mid, lo)) && glm::all(glm::lessThan(mid, hi)) && !cut(mid) && !walkway(mid, a, b, c) && !acrossDoor(a, b, c) && !acrossInsideDoor(a, b, c) &&
                glm::length(glm::cross(b - a, c - a)) > 1e-7f)
                tris->push_back({a, b, c});
        }
    const std::string name = std::to_string(model);
    s.cabin = std::async(std::launch::async, [tris, name]() -> JPH::RefConst<JPH::Shape> {
                  JPH::TriangleList list;
                  list.reserve(tris->size());
                  for (const Tri& t : *tris)
                      list.push_back(JPH::Triangle(JPH::Float3(t.a.x, t.a.y, t.a.z), JPH::Float3(t.b.x, t.b.y, t.b.z),
                                                   JPH::Float3(t.c.x, t.c.y, t.c.z)));
                  if (list.empty())
                      return nullptr;
                  const auto t0 = std::chrono::steady_clock::now();
                  JPH::MeshShapeSettings settings(list);
                  auto r = settings.Create();
                  redline::log::info("Walk-in cabin shape for model " + name + ": " + std::to_string(list.size()) + " triangles in " +
                                     std::to_string(int(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count())) + " ms");
                  if (r.IsValid())
                      return r.Get();
                  redline::log::warn("Walk-in cabin for model " + name + ": " + std::string(r.GetError().c_str()));
                  return nullptr;
              }).share();
    return s.cabin;
}

void WalkIn::place(Cabin& c, const Car& car, const WalkInPlan& plan)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    JPH::RVec3 pos;
    JPH::Quat rot;
    bi.GetPositionAndRotation(car.vehicle->body(), pos, rot);
    c.position = toGlm(JPH::Vec3(pos));
    c.rotation = toGlm(rot);
    bi.SetPositionAndRotation(c.body, pos, rot, JPH::EActivation::DontActivate);
    const float open = plan.opening ? 1.0f : plan.door >= 0 && plan.door < 4 ? car.door[size_t(plan.door)] : 0.0f;
    // The doorway stands open only while the door does (nearly all the way).
    const glm::vec3 doorAt = open > 0.8f ? c.position + kAway : c.position + c.rotation * ((plan.doorLo + plan.doorHi) * 0.5f);
    bi.SetPositionAndRotation(c.door, JPH::RVec3(toJolt(doorAt)), rot, JPH::EActivation::DontActivate);
    if (!c.step.IsInvalid()) {
        const glm::quat r = c.rotation * c.rampTurn;
        // (Its top along the line from foot to threshold: the box's middle a half-thickness under it.)
        const glm::vec3 mid = (plan.rampLo + plan.rampHi) * 0.5f;
        const glm::vec3 at = open > 0.5f ? c.position + c.rotation * mid - r * glm::vec3(0.0f, 0.03f, 0.0f) : c.position + kAway;
        bi.SetPositionAndRotation(c.step, JPH::RVec3(toJolt(at)), toJolt(r), JPH::EActivation::DontActivate);
    }
}

void WalkIn::before(const std::vector<std::unique_ptr<Car>>& cars, const std::vector<CarModelData>& models, Player& player,
                    const Car* driving, const CarFences* fences, float dt)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 me = player.feet();
    const bool onFoot = player.state() == Player::State::OnFoot || player.state() == Player::State::GettingUp;
    uint32_t inside = 0;
    std::vector<uint32_t> seen;
    for (const auto& cp : cars) {
        Car& car = *cp;
        const CarModelData& md = models[size_t(car.model)];
        if (!md.walk || car.crash)
            continue;
        const WalkInPlan& plan = *md.walk;
        // Its pieces that open by hand ease toward where they were put (about 0.6 s end to end).
        if (car.use.size() != plan.uses.size()) {
            car.use.assign(plan.uses.size(), 0.0f);
            car.useTarget.assign(plan.uses.size(), 0.0f);
        }
        for (size_t u = 0; u < car.use.size(); ++u) {
            const float d = car.useTarget[u] - car.use[u];
            car.use[u] += std::clamp(d, -dt / 0.6f, dt / 0.6f);
        }
        if (plan.low || glm::length(car.current.position - me) > kRange + std::max(plan.hi.z, -plan.lo.z))
            continue;
        if (md.body.indices.empty())
            continue; // (its light pack isn't in yet)
        seen.push_back(car.id);
        auto it = m_cabins.find(car.id);
        if (it == m_cabins.end() || it->second.model != car.model) {
            auto f = cabinShape(car.model, md);
            if (f.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                continue;
            JPH::RefConst<JPH::Shape> shape = f.get();
            if (!shape)
                continue;
            if (it != m_cabins.end())
                drop(it->second);
            Cabin c;
            c.model = car.model;
            c.plan = md.walk;
            const JPH::RVec3 at(toJolt(car.current.position));
            const JPH::Quat q = toJolt(car.current.rotation);
            JPH::BodyCreationSettings s(shape, at, q, JPH::EMotionType::Kinematic, Layers::PeopleOnly);
            s.mFriction = 0.9f;
            c.body = bi.CreateAndAddBody(s, JPH::EActivation::DontActivate);
            const glm::vec3 half = glm::max((plan.doorHi - plan.doorLo) * 0.5f, glm::vec3(0.05f));
            JPH::BodyCreationSettings d(new JPH::BoxShape(toJolt(half)), at, q, JPH::EMotionType::Kinematic, Layers::PeopleOnly);
            c.door = bi.CreateAndAddBody(d, JPH::EActivation::DontActivate);
            if (plan.ramp) {
                const glm::vec3 d = plan.rampHi - plan.rampLo;
                const float run = glm::length(glm::vec2(d.x, d.z));
                c.rampTurn = glm::angleAxis(std::atan2(-d.z, d.x), glm::vec3(0.0f, 1.0f, 0.0f)) *
                             glm::angleAxis(std::atan2(d.y, std::max(run, 0.01f)), glm::vec3(0.0f, 0.0f, 1.0f));
                JPH::BodyCreationSettings st(new JPH::BoxShape(JPH::Vec3(std::max(glm::length(d) * 0.5f, 0.1f), 0.03f, std::max(plan.rampWidth * 0.5f, 0.2f)), 0.01f),
                                             at, q, JPH::EMotionType::Kinematic, Layers::PeopleOnly);
                st.mFriction = 0.9f;
                c.step = bi.CreateAndAddBody(st, JPH::EActivation::DontActivate);
            }
            redline::log::info("Walk-in cabin made for car " + std::to_string(car.id));
            it = m_cabins.emplace(car.id, c).first;
            place(it->second, car, plan);
        }
        // Its own collision shape in a group of its own (unless a coupling gives it one: hitched, or let go of
        // since), so whoever rides inside never meets it.
        if (!bi.GetCollisionGroup(car.vehicle->body()).GetGroupFilter())
            bi.SetCollisionGroup(car.vehicle->body(), JPH::CollisionGroup(groupTable(), JPH::CollisionGroup::GroupID(kGroupBase + car.id), 0));
        if (!onFoot || &car == driving)
            continue;
        // In it, or stepping into its open doorway.
        const glm::vec3 local = glm::inverse(car.current.rotation) * (me - car.current.position);
        const glm::vec3 doorMid = (plan.doorLo + plan.doorHi) * 0.5f;
        const float open = plan.opening ? 1.0f : car.door[size_t(plan.door & 3)];
        const bool atDoor = glm::length(glm::vec2(local.x - doorMid.x, local.z - doorMid.z)) < 1.4f && local.y < plan.hi.y;
        if (plan.contains(local, 0.05f) || (atDoor && open > 0.5f)) {
            inside = car.id;
            // The door stays open while he's in the doorway.
            if (atDoor && !plan.opening && car.doorTarget[size_t(plan.door & 3)] > 0.5f)
                car.doorHold[size_t(plan.door & 3)] = std::max(car.doorHold[size_t(plan.door & 3)], 1.0f);
            // Doors inside open as he comes to them, and swing shut behind him.
            for (size_t u = 0; u < plan.uses.size(); ++u)
                if (plan.uses[u].door) {
                    const glm::vec3 c = (plan.uses[u].lo + plan.uses[u].hi) * 0.5f;
                    const bool near = glm::length(glm::vec2(local.x - c.x, local.z - c.z)) < 1.0f && std::abs(local.y - plan.uses[u].lo.y) < 1.2f;
                    car.useTarget[u] = near ? 1.0f : 0.0f;
                }
        }
    }
    // Cabins of vehicles gone, wrecked or left behind.
    for (auto it = m_cabins.begin(); it != m_cabins.end();)
        if (std::find(seen.begin(), seen.end(), it->first) == seen.end()) {
            drop(it->second);
            it = m_cabins.erase(it);
        } else {
            ++it;
        }
    if (inside && !m_cabins.count(inside))
        inside = 0;
    // Through its own collision shape (and the walkers' fence round it), his rigid copy clear of it.
    std::vector<JPH::BodyID> skip = player.ignoredBodies();
    if (const Car* c = [&]() -> const Car* {
            for (const auto& cp : cars)
                if (cp->id == inside)
                    return cp.get();
            return nullptr;
        }()) {
        auto add = [&](JPH::BodyID b) {
            if (!b.IsInvalid() && std::find(skip.begin(), skip.end(), b) == skip.end())
                skip.push_back(b);
        };
        add(c->vehicle->body());
        if (fences)
            add(fences->fenceOf(c->id));
        if (skip != player.ignoredBodies())
            player.ignoreBodies(skip);
    } else if (m_inside) {
        // Just out: let go of the last one's shapes (the aircraft's own entries stay).
        std::vector<JPH::BodyID> keep;
        for (JPH::BodyID b : skip) {
            bool his = false;
            for (const auto& cp : cars)
                if (cp->id == m_inside && (b == cp->vehicle->body() || (fences && b == fences->fenceOf(cp->id))))
                    his = true;
            if (!his)
                keep.push_back(b);
        }
        player.ignoreBodies(std::move(keep));
    }
    const JPH::BodyID inner = player.innerBody();
    if (!inner.IsInvalid()) {
        const JPH::CollisionGroup now = bi.GetCollisionGroup(inner);
        if (inside) {
            // (Hitched, it's in its coupling's group: he takes that group's riders' place, clear of both.)
            JPH::CollisionGroup want = riderGroup(inside);
            for (const auto& cp : cars)
                if (cp->id == inside) {
                    const JPH::CollisionGroup hull = bi.GetCollisionGroup(cp->vehicle->body());
                    if (hull.GetGroupFilter() && hull.GetGroupFilter() != groupTable())
                        want = JPH::CollisionGroup(hull.GetGroupFilter(), hull.GetGroupID(), kCoupledRider);
                }
            if (now.GetGroupID() != want.GetGroupID() || now.GetGroupFilter() != want.GetGroupFilter() || now.GetSubGroupID() != want.GetSubGroupID())
                bi.SetCollisionGroup(inner, want);
        } else if (now.GetGroupFilter() == groupTable() || (now.GetGroupFilter() && now.GetSubGroupID() == kCoupledRider)) {
            bi.SetCollisionGroup(inner, JPH::CollisionGroup());
        }
    }
    m_inside = inside;
}

bool WalkIn::after(const std::vector<std::unique_ptr<Car>>& cars, Player& player, uint32_t rider, glm::mat4& move, float& yaw)
{
    bool carried = false;
    for (const auto& cp : cars) {
        const auto it = m_cabins.find(cp->id);
        if (it == m_cabins.end())
            continue;
        Cabin& c = it->second;
        const glm::mat4 was = frame(c.position, c.rotation);
        const glm::quat wasRot = c.rotation;
        place(c, *cp, *c.plan);
        if (cp->id != rider)
            continue;
        move = frame(c.position, c.rotation) * glm::inverse(was);
        const glm::vec3 f0 = wasRot * glm::vec3(0, 0, 1), f1 = c.rotation * glm::vec3(0, 0, 1);
        yaw = std::atan2(f1.x, f1.z) - std::atan2(f0.x, f0.z);
        while (yaw > kPi)
            yaw -= 2.0f * kPi;
        while (yaw < -kPi)
            yaw += 2.0f * kPi;
        if (cp->id == m_inside && (player.state() == Player::State::OnFoot || player.state() == Player::State::GettingUp))
            player.carry(move, yaw);
        carried = true;
    }
    return carried;
}

float WalkIn::cabinRay(uint32_t car, const glm::vec3& from, const glm::vec3& to) const
{
    const auto it = m_cabins.find(car);
    if (it == m_cabins.end())
        return 1.0f;
    const JPH::TransformedShape ts = m_physics.bodies().GetTransformedShape(it->second.body);
    const JPH::RRayCast ray{JPH::RVec3(toJolt(from)), toJolt(to - from)};
    JPH::RayCastSettings settings;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> hit;
    ts.CastRay(ray, settings, hit);
    return hit.HadHit() ? std::clamp(hit.mHit.mFraction, 0.0f, 1.0f) : 1.0f;
}

} // namespace sandbox
