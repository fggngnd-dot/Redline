#include "valuables/LootPhysics.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace sandbox::valuables {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kTick = 1.0f / 180.0f;
constexpr float S = kLootScale;
constexpr float kAirDensity = 1.2f; // kg/m3

// Layers: the copied world (never moves, or moved by us), and loot.
constexpr JPH::ObjectLayer kStill = 0, kLoot = 1;
// User data: loot bodies carry 1 + their handle; copied bodies 0.

class Broad final : public JPH::BroadPhaseLayerInterface {
public:
    unsigned GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override
    {
        return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(l));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Loot"; }
#endif
};
class VsBroad final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override
    {
        return a == kLoot || b != JPH::BroadPhaseLayer(0);
    }
};
class Pairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return a == kLoot || b == kLoot; }
};

// The real world's layers worth copying: everything solid except ragdolls.
class CopyLayers final : public JPH::ObjectLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer l) const override { return l != redline::physics::Layers::Ragdoll; }
};

float friction(Family f)
{
    switch (f) {
    case Family::Gem: return 0.25f;     // polished stone on wood or steel
    case Family::Metal: return 0.35f;   // gold on steel shelving
    case Family::Coin: return 0.3f;
    case Family::Jewelry: return 0.4f;
    case Family::Cash: return 0.55f;    // paper grips
    case Family::Paper: return 0.5f;
    case Family::Gadget: return 0.5f;
    case Family::Bag: return 0.8f;      // nylon on the floor
    }
    return 0.4f;
}
float bounce(Family f)
{
    switch (f) {
    case Family::Gem: return 0.35f;
    case Family::Metal: return 0.12f;  // gold is soft: a bar lands with a thud
    case Family::Coin: return 0.4f;
    case Family::Jewelry: return 0.2f;
    case Family::Cash: case Family::Paper: return 0.02f;
    case Family::Gadget: return 0.25f;
    case Family::Bag: return 0.05f;
    }
    return 0.2f;
}

} // namespace

struct LootPhysics::Body {
    bool used = false;
    Family family = Family::Gem;
    Shape shape = Shape::Box;
    float mass = 0.0f;
    glm::vec3 size{0.0f};
    std::vector<JPH::BodyID> ids;           // one, or a chain's links
    std::vector<JPH::Constraint*> joints;
};

struct LootPhysics::World final : public JPH::ContactListener {
    Broad broad;
    VsBroad vsBroad;
    Pairs pairs;
    JPH::TempAllocatorMalloc temp;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    std::vector<Body> bodies;
    std::vector<JPH::BodyID> floors;
    struct Mirror {
        JPH::BodyID local;
        bool moving = false;
        float lastSeen = 0.0f;
        const JPH::Shape* shape = nullptr; // the real body's, when copied (it can change: a truck's doors)
    };
    std::unordered_map<uint32_t, Mirror> mirrors; // by the real body's id
    JPH::BodyID pusher;
    std::vector<Clink> clinks;
    float clock = 0.0f;

    World()
    {
        system.Init(8192, 0, 8192, 4096, broad, vsBroad, pairs);
        system.SetGravity(JPH::Vec3(0.0f, -9.81f * S, 0.0f));
        JPH::PhysicsSettings ps;
        ps.mPenetrationSlop = 0.004f;          // 0.4 mm at life size
        ps.mSpeculativeContactDistance = 0.01f;
        ps.mPointVelocitySleepThreshold = 0.05f; // 5 mm/s
        system.SetPhysicsSettings(ps);
        system.SetContactListener(this);
    }

    const Body* bodyOf(const JPH::Body& b) const
    {
        const uint64_t u = b.GetUserData();
        return u > 0 && u <= bodies.size() ? &bodies[size_t(u - 1)] : nullptr;
    }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override
    {
        const Body* la = bodyOf(a);
        const Body* lb = bodyOf(b);
        const Body* loot = la ? la : lb;
        if (!loot || clinks.size() >= 48)
            return;
        const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        const JPH::Vec3 v = a.GetPointVelocity(at) - b.GetPointVelocity(at);
        const float into = std::abs(v.Dot(m.mWorldSpaceNormal)) / S;
        if (into < 0.15f)
            return;
        Clink c;
        c.position = glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())); // local: made world by the caller
        c.speed = into;
        c.family = loot->family;
        c.shape = loot->shape;
        c.mass = loot->mass / float(std::max<size_t>(1, loot->ids.size()));
        c.onLoot = la && lb;
        clinks.push_back(c);
    }
};

LootPhysics::LootPhysics()
{
    redline::physics::initializePhysics();
    m_world_ = std::make_unique<World>();
}

LootPhysics::~LootPhysics()
{
    for (size_t i = 0; i < m_world_->bodies.size(); ++i)
        remove(int(i));
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (auto& [id, m] : m_world_->mirrors) {
        bi.RemoveBody(m.local);
        bi.DestroyBody(m.local);
    }
    for (JPH::BodyID id : m_world_->floors) {
        bi.RemoveBody(id);
        bi.DestroyBody(id);
    }
    if (!m_world_->pusher.IsInvalid()) {
        bi.RemoveBody(m_world_->pusher);
        bi.DestroyBody(m_world_->pusher);
    }
}

void LootPhysics::recentre(const glm::vec3& near)
{
    if (!m_haveOrigin) {
        m_origin = near;
        m_haveOrigin = true;
        return;
    }
    // Only with nothing in it of its own: start over round here (keeps the numbers small).
    if (bodyCount() > 0 || !m_world_->floors.empty() || glm::length(near - m_origin) < 150.0f)
        return;
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (auto& [id, m] : m_world_->mirrors) {
        bi.RemoveBody(m.local);
        bi.DestroyBody(m.local);
    }
    m_world_->mirrors.clear();
    if (!m_world_->pusher.IsInvalid()) {
        bi.RemoveBody(m_world_->pusher);
        bi.DestroyBody(m_world_->pusher);
        m_world_->pusher = JPH::BodyID();
    }
    m_origin = near;
}

void LootPhysics::addFloor(const glm::vec3& centre, const glm::vec3& half)
{
    recentre(centre);
    JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(half * S), 0.02f), JPH::RVec3(toJolt(toLocal(centre))), JPH::Quat::sIdentity(),
                                JPH::EMotionType::Static, kStill);
    s.mFriction = 0.6f;
    s.mRestitution = 0.3f;
    m_world_->floors.push_back(m_world_->system.GetBodyInterface().CreateAndAddBody(s, JPH::EActivation::DontActivate));
}

int LootPhysics::add(const Kind& kind, const Pose& pose, const std::vector<glm::vec3>& hull, const glm::vec3& velocity,
                     const glm::vec3& spin, bool asleep)
{
    m_mirrorsDirty = true;
    recentre(pose.position);
    int handle = -1;
    for (size_t i = 0; i < m_world_->bodies.size(); ++i)
        if (!m_world_->bodies[i].used) {
            handle = int(i);
            break;
        }
    if (handle < 0) {
        handle = int(m_world_->bodies.size());
        m_world_->bodies.emplace_back();
    }
    Body& b = m_world_->bodies[size_t(handle)];
    b = Body{};
    b.used = true;
    b.family = kind.family;
    b.shape = kind.shape;
    b.mass = kind.mass;
    b.size = kind.size;

    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    const glm::vec3 h = kind.size * 0.5f * S;
    auto make = [&](const JPH::Shape* shape, const glm::vec3& at, const glm::quat& rot, float mass) {
        JPH::BodyCreationSettings s(shape, JPH::RVec3(toJolt(toLocal(at))), toJolt(rot), JPH::EMotionType::Dynamic, kLoot);
        s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        s.mMassPropertiesOverride.mMass = std::max(mass, 1e-5f);
        // Small, fast things go through thin shelves at one check a tick: sweep them.
        s.mMotionQuality = JPH::EMotionQuality::LinearCast;
        s.mFriction = friction(kind.family);
        s.mRestitution = bounce(kind.family);
        s.mLinearDamping = kind.shape == Shape::Sheet ? 0.0f : kind.shape == Shape::Chain ? 0.2f : 0.01f; // paper gets real drag in step()
        // Rolling resistance for round things (Jolt rolls a sphere forever), and
        // the friction inside a chain's links.
        s.mAngularDamping = kind.shape == Shape::Sheet ? 0.6f
                          : kind.shape == Shape::Sphere ? 0.9f : kind.shape == Shape::Cylinder ? 0.35f
                          : kind.shape == Shape::Chain ? 1.5f : 0.05f;
        s.mMaxLinearVelocity = 60.0f * S;
        s.mMaxAngularVelocity = 300.0f;
        s.mLinearVelocity = toJolt(velocity * S);
        s.mAngularVelocity = toJolt(spin);
        s.mUserData = uint64_t(handle) + 1;
        const JPH::BodyID id = bi.CreateAndAddBody(s, asleep ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
        b.ids.push_back(id);
        return id;
    };

    if (kind.shape == Shape::Chain) {
        // A string of short capsules on ball joints, laid out along the pose's z.
        const float length = kind.size.z;
        const int n = std::clamp(int(length / 0.03f), 6, 24);
        const float seg = length / float(n);
        const float r = std::max(kind.size.x * 0.5f, 0.0015f) * S;
        const float halfLen = std::max(seg * 0.5f * S - r, 0.0005f);
        JPH::Ref<JPH::Shape> link = new JPH::RotatedTranslatedShape(JPH::Vec3::sZero(),
                                                                   JPH::Quat::sRotation(JPH::Vec3::sAxisX(), 1.5707963f),
                                                                   new JPH::CapsuleShape(halfLen, r));
        const glm::vec3 along = pose.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
            make(link, pose.position + along * (seg * (float(i) + 0.5f) - length * 0.5f), pose.rotation, kind.mass / float(n));
        for (int i = 0; i + 1 < n; ++i) {
            JPH::PointConstraintSettings ps;
            ps.mSpace = JPH::EConstraintSpace::WorldSpace;
            const glm::vec3 joint = toLocal(pose.position + along * (seg * float(i + 1) - length * 0.5f));
            ps.mPoint1 = ps.mPoint2 = JPH::RVec3(toJolt(joint));
            JPH::Constraint* c = bi.CreateConstraint(&ps, b.ids[size_t(i)], b.ids[size_t(i + 1)]);
            m_world_->system.AddConstraint(c);
            b.joints.push_back(c);
        }
        return handle;
    }

    JPH::Ref<JPH::Shape> shape;
    const float minHalf = std::min(h.x, std::min(h.y, h.z));
    switch (kind.shape) {
    case Shape::Sphere:
        shape = new JPH::SphereShape(std::max(h.x, 0.001f));
        break;
    case Shape::Cylinder:
        shape = new JPH::CylinderShape(std::max(h.y, 0.0008f), std::max(h.x, 0.001f), std::min(0.02f, h.y * 0.4f));
        break;
    case Shape::Hull:
        if (hull.size() >= 4) {
            JPH::Array<JPH::Vec3> pts;
            const size_t stride = std::max<size_t>(1, hull.size() / 200);
            for (size_t i = 0; i < hull.size(); i += stride)
                pts.push_back(toJolt(hull[i] * S));
            JPH::ConvexHullShapeSettings hs(pts, std::min(0.02f, minHalf * 0.2f));
            JPH::ShapeSettings::ShapeResult r = hs.Create();
            if (r.IsValid())
                shape = r.Get();
        }
        break;
    case Shape::Sheet: {
        // Paper is a tenth of a millimetre: collide as a millimetre so it never sinks into the slack.
        const glm::vec3 hh(h.x, std::max(h.y, 0.0005f * S), h.z);
        shape = new JPH::BoxShape(toJolt(hh), std::min(0.004f, hh.y * 0.4f));
        break;
    }
    default:
        break;
    }
    if (!shape)
        shape = new JPH::BoxShape(toJolt(glm::max(h, glm::vec3(0.0006f * S))), std::min(0.02f, std::max(minHalf, 0.0006f * S) * 0.25f));
    make(shape, pose.position, pose.rotation, kind.mass);
    return handle;
}

void LootPhysics::remove(int handle)
{
    if (!alive(handle))
        return;
    Body& b = m_world_->bodies[size_t(handle)];
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (JPH::Constraint* c : b.joints)
        m_world_->system.RemoveConstraint(c);
    b.joints.clear();
    for (JPH::BodyID id : b.ids) {
        bi.RemoveBody(id);
        bi.DestroyBody(id);
    }
    b = Body{};
}

bool LootPhysics::alive(int handle) const
{
    return handle >= 0 && size_t(handle) < m_world_->bodies.size() && m_world_->bodies[size_t(handle)].used;
}

Pose LootPhysics::pose(int handle) const
{
    Pose p;
    if (!alive(handle))
        return p;
    const JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    // A chain is where its middle link is.
    const auto& ids = m_world_->bodies[size_t(handle)].ids;
    const JPH::BodyID id = ids[ids.size() / 2];
    const JPH::RVec3 at = bi.GetPosition(id);
    p.position = toWorld(glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())));
    p.rotation = glm::normalize(toGlm(bi.GetRotation(id)));
    return p;
}

void LootPhysics::links(int handle, std::vector<Pose>& out) const
{
    out.clear();
    if (!alive(handle))
        return;
    const JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (JPH::BodyID id : m_world_->bodies[size_t(handle)].ids) {
        const JPH::RVec3 at = bi.GetPosition(id);
        out.push_back({toWorld(glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ()))), glm::normalize(toGlm(bi.GetRotation(id)))});
    }
}

bool LootPhysics::sleeping(int handle) const
{
    if (!alive(handle))
        return true;
    const JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (JPH::BodyID id : m_world_->bodies[size_t(handle)].ids)
        if (bi.IsActive(id))
            return false;
    return true;
}

glm::vec3 LootPhysics::velocity(int handle) const
{
    if (!alive(handle))
        return glm::vec3(0.0f);
    return toGlm(m_world_->system.GetBodyInterface().GetLinearVelocity(m_world_->bodies[size_t(handle)].ids.front())) / S;
}

void LootPhysics::push(int handle, const glm::vec3& impulse)
{
    if (!alive(handle))
        return;
    // Scaled world: an impulse m*v carries the speed's scale.
    for (JPH::BodyID id : m_world_->bodies[size_t(handle)].ids)
        m_world_->system.GetBodyInterface().AddImpulse(id, toJolt(impulse * S / float(m_world_->bodies[size_t(handle)].ids.size())));
}

void LootPhysics::setPusher(const glm::vec3& feet, float radius, float height)
{
    if (!m_haveOrigin)
        return;
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    const glm::vec3 centre = toLocal(feet + glm::vec3(0.0f, height * 0.5f, 0.0f));
    if (m_world_->pusher.IsInvalid()) {
        JPH::BodyCreationSettings s(new JPH::CapsuleShape(std::max(height * 0.5f - radius, 0.05f) * S, radius * S),
                                    JPH::RVec3(toJolt(centre)), JPH::Quat::sIdentity(), JPH::EMotionType::Kinematic, kStill);
        s.mFriction = 0.6f;
        m_world_->pusher = bi.CreateAndAddBody(s, JPH::EActivation::Activate);
        return;
    }
    bi.MoveKinematic(m_world_->pusher, JPH::RVec3(toJolt(centre)), JPH::Quat::sIdentity(), 1.0f / 60.0f);
}

void LootPhysics::refreshMirrors()
{
    if (!m_world)
        return;
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    const JPH::PhysicsSystem& real = m_world->system();
    const JPH::BodyLockInterface& locks = real.GetBodyLockInterface();
    CopyLayers layers;
    // Around everything loose, a box of the real world (so whatever wakes it
    // up, the shelf under it is already there).
    for (const Body& b : m_world_->bodies) {
        if (!b.used)
            continue;
        const JPH::RVec3 at = bi.GetPosition(b.ids.front());
        const glm::vec3 w = toWorld(glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())));
        const glm::vec3 v = toGlm(bi.GetLinearVelocity(b.ids.front())) / S;
        const float reach = 1.2f + std::max(b.size.x, std::max(b.size.y, b.size.z)) + glm::length(v) * 0.6f;
        JPH::AABox box(toJolt(w - glm::vec3(reach)), toJolt(w + glm::vec3(reach)));
        JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
        real.GetBroadPhaseQuery().CollideAABox(box, hits, {}, layers);
        for (const JPH::BodyID& rid : hits.mHits) {
            auto found = m_world_->mirrors.find(rid.GetIndexAndSequenceNumber());
            if (found != m_world_->mirrors.end()) {
                found->second.lastSeen = m_world_->clock;
                continue;
            }
            JPH::BodyLockRead lock(locks, rid);
            if (!lock.Succeeded())
                continue;
            const JPH::Body& rb = lock.GetBody();
            if (rb.IsSensor())
                continue;
            const bool moving = !rb.IsStatic();
            const JPH::RVec3 rp = rb.GetPosition();
            const glm::vec3 pos = toLocal(glm::vec3(float(rp.GetX()), float(rp.GetY()), float(rp.GetZ())));
            JPH::BodyCreationSettings s(new JPH::ScaledShape(rb.GetShape(), JPH::Vec3::sReplicate(S)), JPH::RVec3(toJolt(pos)),
                                        rb.GetRotation(), moving ? JPH::EMotionType::Kinematic : JPH::EMotionType::Static, kStill);
            s.mFriction = std::max(rb.GetFriction(), 0.45f);
            s.mRestitution = std::clamp(rb.GetRestitution(), 0.2f, 0.5f);
            World::Mirror m;
            m.local = bi.CreateAndAddBody(s, moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
            m.moving = moving;
            m.shape = rb.GetShape();
            m.lastSeen = m_world_->clock;
            m_world_->mirrors.emplace(rid.GetIndexAndSequenceNumber(), m);
        }
    }
    // Let go of what nothing has been near for a while.
    for (auto it = m_world_->mirrors.begin(); it != m_world_->mirrors.end();) {
        if (m_world_->clock - it->second.lastSeen > 3.0f) {
            bi.RemoveBody(it->second.local);
            bi.DestroyBody(it->second.local);
            it = m_world_->mirrors.erase(it);
        } else {
            ++it;
        }
    }
}

void LootPhysics::step(float dt)
{
    if (dt <= 0.0f)
        return;
    JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    m_mirrorClock += dt;
    if (m_mirrorClock > 0.25f || m_mirrorsDirty) {
        m_mirrorClock = 0.0f;
        m_mirrorsDirty = false;
        refreshMirrors();
    }
    // Copied things that move (lift cars, doors, cars, people) follow the real ones.
    if (m_world) {
        const JPH::BodyLockInterface& locks = m_world->system().GetBodyLockInterface();
        for (auto& [rid, m] : m_world_->mirrors) {
            if (!m.moving)
                continue;
            JPH::BodyLockRead lock(locks, JPH::BodyID(rid));
            if (!lock.Succeeded())
                continue;
            const JPH::RVec3 rp = lock.GetBody().GetPosition();
            const glm::vec3 pos = toLocal(glm::vec3(float(rp.GetX()), float(rp.GetY()), float(rp.GetZ())));
            if (lock.GetBody().GetShape() != m.shape) { // reshaped (an armored truck's doors swung open)
                m.shape = lock.GetBody().GetShape();
                bi.SetShape(m.local, new JPH::ScaledShape(m.shape, JPH::Vec3::sReplicate(S)), false, JPH::EActivation::Activate);
            }
            bi.MoveKinematic(m.local, JPH::RVec3(toJolt(pos)), lock.GetBody().GetRotation(), dt);
        }
    }
    const int ticks = std::clamp(int(std::lround(dt / kTick)), 1, 8);
    const float h = dt / float(ticks);
    for (int t = 0; t < ticks; ++t) {
        // Paper: air pushes on its face far harder than along it, so a note
        // tumbles and drifts instead of dropping (drag 0.5 rho Cd A v^2).
        for (const Body& b : m_world_->bodies) {
            if (!b.used || b.shape != Shape::Sheet)
                continue;
            const JPH::BodyID id = b.ids.front();
            if (!bi.IsActive(id))
                continue;
            const glm::vec3 v = toGlm(bi.GetLinearVelocity(id)) / S;
            if (glm::length(v) < 0.03f && bi.GetAngularVelocity(id).Length() < 0.3f)
                continue; // still air: let it sleep
            const glm::vec3 n = toGlm(bi.GetRotation(id) * JPH::Vec3::sAxisY());
            const float area = b.size.x * b.size.z;
            const float vn = glm::dot(v, n);
            const glm::vec3 vt = v - n * vn;
            const glm::vec3 drag = -n * (0.5f * kAirDensity * 1.17f * area * vn * std::abs(vn)) -
                                   vt * (0.5f * kAirDensity * 0.02f * area * glm::length(vt));
            // Lift off the centre (flutter): the push lands toward the leading edge.
            const glm::vec3 lead = glm::length(vt) > 1e-4f ? glm::normalize(vt) * (std::min(b.size.x, b.size.z) * 0.12f) : glm::vec3(0.0f);
            const JPH::RVec3 at = bi.GetCenterOfMassPosition(id) + toJolt(lead * S);
            bi.AddForce(id, toJolt(drag * S), at);
            // Air resists the sheet turning, hard (it's all surface and no weight):
            // a tumbling plate's drag torque, about c rho A L^3 |w| w.
            const glm::vec3 w = toGlm(bi.GetAngularVelocity(id));
            const float L = std::max(b.size.x, b.size.z);
            const glm::vec3 torque = -w * (glm::length(w) * 0.12f * kAirDensity * area * L * L * L);
            bi.AddTorque(id, toJolt(torque * (S * S)));
        }
        m_world_->system.Update(h, 1, &m_world_->temp, &m_world_->jobs);
        m_world_->clock += h;
    }
}

std::vector<Clink> LootPhysics::takeClinks()
{
    std::vector<Clink> out;
    out.swap(m_world_->clinks);
    for (Clink& c : out)
        c.position = toWorld(c.position);
    return out;
}

int LootPhysics::bodyCount() const
{
    int n = 0;
    for (const Body& b : m_world_->bodies)
        n += b.used ? int(b.ids.size()) : 0;
    return n;
}

int LootPhysics::mirroredCount() const { return int(m_world_->mirrors.size()); }

int LootPhysics::awakeCount() const
{
    int n = 0;
    const JPH::BodyInterface& bi = m_world_->system.GetBodyInterface();
    for (const Body& b : m_world_->bodies)
        if (b.used)
            for (JPH::BodyID id : b.ids)
                n += bi.IsActive(id) ? 1 : 0;
    return n;
}

} // namespace sandbox::valuables
