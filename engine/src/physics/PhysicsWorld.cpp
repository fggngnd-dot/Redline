#include "redline/physics/PhysicsWorld.h"
#include "redline/Log.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/RegisterTypes.h>

#include <atomic>
#include <chrono>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

namespace redline::physics {

namespace {

// Jolt has a little global setup (memory allocator, type registry) that must
// happen once before any PhysicsWorld exists.
void joltTrace(const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    log::info(std::string("[Jolt] ") + buf);
}

namespace BroadLayers {
constexpr JPH::BroadPhaseLayer Static(0);
constexpr JPH::BroadPhaseLayer Moving(1);
constexpr unsigned Count = 2;
} // namespace BroadLayers

// Two broad-phase trees: one for the (huge, never moving) world, one for
// everything that moves. Keeps queries quick in a big streamed map.
class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    unsigned GetNumBroadPhaseLayers() const override { return BroadLayers::Count; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
    {
        return layer == Layers::Static ? BroadLayers::Static : BroadLayers::Moving;
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override
    {
        return layer == BroadLayers::Static ? "Static" : "Moving";
    }
#endif
};

// Who collides with whom.
//              Static  Moving  Ragdoll  Character
//   Static       -       x       x        x
//   Moving       x       x       x        x
//   Ragdoll      x       x       x        -     (a character's own ragdoll replaces it)
//   Character    x       x       -        -
//   PeopleOnly: only Character (and the characters' own sweeps, which use Character's filter)
bool layersCollide(JPH::ObjectLayer a, JPH::ObjectLayer b)
{
    if (a > b)
        std::swap(a, b);
    if (b == Layers::PeopleOnly)
        return a == Layers::Character;
    if (a == Layers::Static)
        return b != Layers::Static;
    if (a == Layers::Moving)
        return true;
    if (a == Layers::Ragdoll)
        return b == Layers::Ragdoll;
    return false; // Character vs Character: characters handle each other themselves
}

class ObjectPairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return layersCollide(a, b); }
};

class ObjectVsBroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override
    {
        if (broad == BroadLayers::Static)
            return layer != Layers::Static;
        return true;
    }
};

// Query filters: "only the static world" or "anything solid".
class QueryLayerFilter final : public JPH::ObjectLayerFilter {
public:
    explicit QueryLayerFilter(bool staticOnly) : m_staticOnly(staticOnly) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override
    {
        return m_staticOnly ? layer == Layers::Static : (layer == Layers::Static || layer == Layers::Moving);
    }

private:
    bool m_staticOnly;
};

class QueryBroadFilter final : public JPH::BroadPhaseLayerFilter {
public:
    explicit QueryBroadFilter(bool staticOnly) : m_staticOnly(staticOnly) {}
    bool ShouldCollide(JPH::BroadPhaseLayer layer) const override
    {
        return !m_staticOnly || layer == BroadLayers::Static;
    }

private:
    bool m_staticOnly;
};

} // namespace

void initializePhysics()
{
    // Done once and kept for the life of the program: shapes can outlive any
    // one PhysicsWorld (e.g. shared prop shapes), and they need the allocator.
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = joltTrace;
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

// Notices hard hits involving heavy things (cars). Jolt calls it from its
// worker threads, so it only records them; the game reads them after the step.
class PhysicsWorld::ImpactListener final : public JPH::ContactListener {
public:
    explicit ImpactListener(PhysicsWorld& world) : m_world(world) {}

    JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg baseOffset,
                                          const JPH::CollideShapeResult& hit) override
    {
        if (!m_world.allowContact)
            return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
        const glm::vec3 point = toGlm(JPH::Vec3(baseOffset + hit.mContactPointOn1));
        return m_world.allowContact(a, b, point) ? JPH::ValidateResult::AcceptContact : JPH::ValidateResult::RejectContact;
    }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m,
                        JPH::ContactSettings& settings) override
    {
        scrape(a, b, m, settings);
        const float massA = float(a.GetUserData()) / 1000.0f, massB = float(b.GetUserData()) / 1000.0f;
        if (std::max(a.IsStatic() ? 0.0f : massA, b.IsStatic() ? 0.0f : massB) < m_world.impactMinMass)
            return;
        const JPH::RVec3 p = m.GetWorldSpaceContactPointOn1(0);
        const JPH::Vec3 rel = a.GetPointVelocity(p) - b.GetPointVelocity(p);
        const float closing = rel.Dot(m.mWorldSpaceNormal); // normal points from a to b
        if (closing < m_world.impactMinSpeed)
            return;
        Impact hit;
        hit.a = a.GetID();
        hit.b = b.GetID();
        hit.point = toGlm(JPH::Vec3(p));
        hit.normal = toGlm(m.mWorldSpaceNormal);
        hit.speed = closing;
        hit.relativeVelocity = toGlm(rel);
        hit.velocityA = toGlm(a.GetLinearVelocity());
        hit.velocityB = toGlm(b.GetLinearVelocity());
        hit.massA = a.IsStatic() ? 0.0f : massA;
        hit.massB = b.IsStatic() ? 0.0f : massB;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_hits.size() < 256)
            m_hits.push_back(hit);
    }

    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m,
                            JPH::ContactSettings& settings) override
    {
        scrape(a, b, m, settings);
    }

    // A car's floor over a ledge (PhysicsWorld::setSoftUnderside): no rigid response, a Scrape instead.
    void scrape(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& settings)
    {
        if (m_world.m_undersides.empty() || settings.mIsSensor)
            return;
        const bool carIsA = !a.IsStatic() && b.IsStatic();
        if (!carIsA && !(a.IsStatic() && !b.IsStatic()))
            return;
        const JPH::Body& car = carIsA ? a : b;
        const auto it = m_world.m_undersides.find(car.GetID().GetIndexAndSequenceNumber());
        if (it == m_world.m_undersides.end())
            return;
        constexpr float kDeepest = 0.2f;    // m: deeper than this it is no ledge (or the floor is sinking): solid
        constexpr float kFloorBand = 0.12f; // m above the floor: higher on the car it's the bumper face or a sill
        if (m.mPenetrationDepth > kDeepest || m.mRelativeContactPointsOn1.empty())
            return;
        const JPH::Quat rot = car.GetRotation();
        const JPH::Vec3 up = rot * JPH::Vec3::sAxisY();
        const JPH::Vec3 push = carIsA ? -m.mWorldSpaceNormal : m.mWorldSpaceNormal; // normal: from a toward b
        if (push.Dot(up) < -0.2f)
            return; // pushing the car down: its roof, or it's upside down
        JPH::RVec3 at = JPH::RVec3::sZero();
        const JPH::uint n = JPH::uint(m.mRelativeContactPointsOn1.size());
        for (JPH::uint i = 0; i < n; ++i)
            at += carIsA ? m.GetWorldSpaceContactPointOn1(i) : m.GetWorldSpaceContactPointOn2(i);
        at /= float(n);
        const JPH::Vec3 local = rot.Conjugated() * JPH::Vec3(at - car.GetPosition());
        if (local.GetY() > it->second + kFloorBand)
            return;
        // (The body's own velocity, not the point's: a car pitching over the kerb swings its floor
        // down onto the edge, and that is still a scrape.)
        const JPH::Vec3 v = car.GetLinearVelocity();
        const float falling = -v.Dot(up);
        const float along = (v + falling * up).Length();
        if (falling > 2.5f || along < 3.0f)
            return; // dropped onto it, or creeping over it: an ordinary solid contact
        settings.mIsSensor = true;
        Scrape sc;
        sc.body = car.GetID();
        sc.point = toGlm(JPH::Vec3(at));
        sc.push = toGlm(push);
        sc.depth = m.mPenetrationDepth;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_scrapes.size() < 512)
            m_scrapes.push_back(sc);
    }

    void scrapesOf(JPH::BodyID body, std::vector<Scrape>& out)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const Scrape& s : m_lastScrapes)
            if (s.body == body)
                out.push_back(s);
    }
    // After a step: what it found is what the cars push back on before the next.
    void turnScrapes()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastScrapes.swap(m_scrapes);
        m_scrapes.clear();
    }

    std::vector<Impact> take()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<Impact> out;
        out.swap(m_hits);
        return out;
    }

private:
    PhysicsWorld& m_world;
    std::mutex m_mutex;
    std::vector<Impact> m_hits;
    std::vector<Scrape> m_scrapes, m_lastScrapes;
};

struct PhysicsWorld::Filters {
    BroadPhaseLayers broadPhaseLayers;
    ObjectVsBroadFilter objectVsBroad;
    ObjectPairFilter objectPairs;
};

PhysicsWorld::PhysicsWorld(const PhysicsSettings& settings)
{
    initializePhysics();
    m_filters = std::make_unique<Filters>();
    m_tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(32 * 1024 * 1024);
    int threads = settings.workerThreads;
    if (threads <= 0)
        threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    m_jobs = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);
    m_system = std::make_unique<JPH::PhysicsSystem>();
    m_system->Init(settings.maxBodies, 0, settings.maxBodyPairs, settings.maxContactConstraints,
                   m_filters->broadPhaseLayers, m_filters->objectVsBroad, m_filters->objectPairs);
    m_system->SetGravity(toJolt(settings.gravity));
    m_impacts = std::make_unique<ImpactListener>(*this);
    m_system->SetContactListener(m_impacts.get());
}

std::vector<Impact> PhysicsWorld::takeImpacts() { return m_impacts->take(); }

void PhysicsWorld::setSoftUnderside(JPH::BodyID body, float floorY) { m_undersides[body.GetIndexAndSequenceNumber()] = floorY; }
void PhysicsWorld::clearSoftUnderside(JPH::BodyID body) { m_undersides.erase(body.GetIndexAndSequenceNumber()); }
void PhysicsWorld::scrapesOf(JPH::BodyID body, std::vector<Scrape>& out) const { m_impacts->scrapesOf(body, out); }

PhysicsWorld::~PhysicsWorld()
{
    // Anything still in the world goes with it.
    if (m_system) {
        JPH::BodyIDVector ids;
        m_system->GetBodies(ids);
        JPH::BodyInterface& bi = m_system->GetBodyInterface();
        for (const JPH::BodyID& id : ids) {
            if (bi.IsAdded(id))
                bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    m_system.reset();
    m_impacts.reset();
    m_jobs.reset();
    m_tempAllocator.reset();
    m_filters.reset();
}

namespace {
std::atomic<int> g_steps{0};
std::atomic<long long> g_stepNanos{0};
} // namespace

int PhysicsWorld::stepsTaken() { return g_steps.load(); }
double PhysicsWorld::stepSeconds() { return double(g_stepNanos.load()) * 1e-9; }

void PhysicsWorld::step(float dt)
{
    const auto t0 = std::chrono::steady_clock::now();
    // One collision step per 1/60 s keeps fast things from tunnelling.
    const int collisionSteps = std::max(1, int(dt * 60.0f + 0.5f));
    m_system->Update(dt, collisionSteps, m_tempAllocator.get(), m_jobs.get());
    m_impacts->turnScrapes();
    g_stepNanos += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
    ++g_steps;
}

JPH::BodyID PhysicsWorld::addStatic(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation)
{
    JPH::BodyCreationSettings s(shape, toJolt(position), toJolt(rotation), JPH::EMotionType::Static, Layers::Static);
    s.mFriction = 0.8f;
    return bodies().CreateAndAddBody(s, JPH::EActivation::DontActivate);
}

JPH::BodyID PhysicsWorld::addDynamic(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation,
                                     float mass, float friction, float restitution, JPH::ObjectLayer layer)
{
    JPH::BodyCreationSettings s(shape, toJolt(position), toJolt(rotation), JPH::EMotionType::Dynamic, layer);
    s.mFriction = friction;
    s.mRestitution = restitution;
    if (mass > 0.0f) {
        s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        s.mMassPropertiesOverride.mMass = mass;
    }
    s.mUserData = uint64_t(std::max(mass, 0.0f) * 1000.0f); // grams: lets characters feel how heavy a hit was
    return bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
}

JPH::BodyID PhysicsWorld::addKinematic(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation,
                                       JPH::ObjectLayer layer)
{
    JPH::BodyCreationSettings s(shape, toJolt(position), toJolt(rotation), JPH::EMotionType::Kinematic, layer);
    s.mFriction = 0.8f;
    s.mUserData = 0;
    return bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
}

void PhysicsWorld::moveKinematic(JPH::BodyID id, const glm::vec3& position, const glm::quat& rotation, float dt)
{
    if (id.IsInvalid())
        return;
    if (dt <= 0.0f)
        bodies().SetPositionAndRotation(id, toJolt(position), toJolt(rotation), JPH::EActivation::Activate);
    else
        bodies().MoveKinematic(id, toJolt(position), toJolt(rotation), dt);
}

void PhysicsWorld::removeAndDestroy(JPH::BodyID id)
{
    if (id.IsInvalid())
        return;
    JPH::BodyInterface& bi = bodies();
    if (bi.IsAdded(id))
        bi.RemoveBody(id);
    bi.DestroyBody(id);
}

RayHit PhysicsWorld::castRay(const glm::vec3& from, const glm::vec3& to, bool staticOnly) const
{
    RayHit out;
    const JPH::RRayCast ray{toJolt(from), toJolt(to - from)};
    JPH::RayCastResult result;
    const QueryBroadFilter broad(staticOnly);
    const QueryLayerFilter layers(staticOnly);
    if (!m_system->GetNarrowPhaseQuery().CastRay(ray, result, broad, layers))
        return out;
    out.hit = true;
    out.fraction = result.mFraction;
    out.point = from + (to - from) * result.mFraction;
    out.body = result.mBodyID;
    JPH::BodyLockRead lock(m_system->GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded())
        out.normal = toGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction)));
    return out;
}

namespace {
class BulletLayerFilter final : public JPH::ObjectLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer) const override
    {
        return layer == Layers::Static || layer == Layers::Moving || layer == Layers::Ragdoll;
    }
};
class IgnoreBodies final : public JPH::BodyFilter {
public:
    explicit IgnoreBodies(const std::vector<JPH::BodyID>& ignore) : m_ignore(ignore) {}
    bool ShouldCollide(const JPH::BodyID& id) const override
    {
        return std::find(m_ignore.begin(), m_ignore.end(), id) == m_ignore.end();
    }

private:
    const std::vector<JPH::BodyID>& m_ignore;
};
} // namespace

RayHit PhysicsWorld::castBullet(const glm::vec3& from, const glm::vec3& to, const std::vector<JPH::BodyID>& ignore) const
{
    RayHit out;
    const JPH::RRayCast ray{toJolt(from), toJolt(to - from)};
    JPH::RayCastResult result;
    const JPH::BroadPhaseLayerFilter broad; // every broad phase layer
    const BulletLayerFilter layers;
    const IgnoreBodies bodies(ignore);
    if (!m_system->GetNarrowPhaseQuery().CastRay(ray, result, broad, layers, bodies))
        return out;
    out.hit = true;
    out.fraction = result.mFraction;
    out.point = from + (to - from) * result.mFraction;
    out.body = result.mBodyID;
    JPH::BodyLockRead lock(m_system->GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded())
        out.normal = toGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction)));
    return out;
}

RayHit PhysicsWorld::castRayIgnoring(const glm::vec3& from, const glm::vec3& to, const std::vector<JPH::BodyID>& ignore) const
{
    RayHit out;
    const JPH::RRayCast ray{toJolt(from), toJolt(to - from)};
    JPH::RayCastResult result;
    const QueryBroadFilter broad(false);
    const QueryLayerFilter layers(false);
    const IgnoreBodies bodies(ignore);
    if (!m_system->GetNarrowPhaseQuery().CastRay(ray, result, broad, layers, bodies))
        return out;
    out.hit = true;
    out.fraction = result.mFraction;
    out.point = from + (to - from) * result.mFraction;
    out.body = result.mBodyID;
    JPH::BodyLockRead lock(m_system->GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded())
        out.normal = toGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction)));
    return out;
}

float PhysicsWorld::sphereCast(const glm::vec3& from, const glm::vec3& to, float radius, bool staticOnly) const
{
    JPH::SphereShape sphere(radius);
    sphere.SetEmbedded();
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(toJolt(from)),
                               toJolt(to - from));
    JPH::ShapeCastSettings settings;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    const QueryBroadFilter broad(staticOnly);
    const QueryLayerFilter layers(staticOnly);
    m_system->GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), collector, broad, layers);
    return collector.HadHit() ? std::clamp(collector.mHit.mFraction, 0.0f, 1.0f) : 1.0f;
}

size_t PhysicsWorld::bodyCount() const
{
    return size_t(m_system->GetNumBodies());
}

size_t PhysicsWorld::activeBodyCount() const
{
    return size_t(m_system->GetNumActiveBodies(JPH::EBodyType::RigidBody));
}

} // namespace redline::physics
