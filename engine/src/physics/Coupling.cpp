#include "redline/physics/Coupling.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline::physics {

namespace {
constexpr float kPi = 3.14159265f;
std::atomic<JPH::CollisionGroup::GroupID> g_nextGroup{0x52490000u}; // "RI": rigs, clear of any other groups
} // namespace

FifthWheel::FifthWheel(PhysicsWorld& world, Vehicle& tractorVehicle, Vehicle& trailerVehicle, const glm::vec3& kingpin,
                       float pitchDegrees, float rollDegrees)
    : m_world(world), m_tractorVehicle(tractorVehicle), m_trailerVehicle(trailerVehicle), m_tractor(tractorVehicle.body()),
      m_trailer(trailerVehicle.body())
{
    const JPH::BodyID tractor = m_tractor, trailer = m_trailer;
    // The drive tyres sit right under the trailer's nose: they mustn't find it with their ray casts.
    tractorVehicle.ignoreForWheels(trailer);
    trailerVehicle.ignoreForWheels(tractor);
    JPH::BodyInterface& bi = world.bodies();
    // The plate and the trailer's nose overlap by design: they don't collide. (Sub-group 2: someone walking about
    // inside either, a caravan's or a walk-in trailer's rider, who mustn't meet their shapes: vehicles/WalkIn.cpp.)
    m_filter = new JPH::GroupFilterTable(3);
    m_filter->DisableCollision(0, 1);
    m_filter->DisableCollision(0, 2);
    m_filter->DisableCollision(1, 2);
    const JPH::CollisionGroup::GroupID group = g_nextGroup++;
    bi.SetCollisionGroup(tractor, JPH::CollisionGroup(m_filter, group, 0));
    bi.SetCollisionGroup(trailer, JPH::CollisionGroup(m_filter, group, 1));

    const glm::quat rot = toGlm(bi.GetRotation(tractor));
    const glm::vec3 up = rot * glm::vec3(0, 1, 0), left = rot * glm::vec3(1, 0, 0);
    JPH::SixDOFConstraintSettings s;
    s.mSpace = JPH::EConstraintSpace::WorldSpace;
    s.mPosition1 = s.mPosition2 = JPH::RVec3(toJolt(kingpin));
    // Twist about the plate's vertical: the trailer's swing (free). Swing about
    // the tractor's left/right axis: the rocker. Swing about the length: the lash.
    s.mAxisX1 = s.mAxisX2 = toJolt(up);
    s.mAxisY1 = s.mAxisY2 = toJolt(left);
    s.mSwingType = JPH::ESwingType::Pyramid;
    s.MakeFixedAxis(JPH::SixDOFConstraintSettings::TranslationX);
    s.MakeFixedAxis(JPH::SixDOFConstraintSettings::TranslationY);
    s.MakeFixedAxis(JPH::SixDOFConstraintSettings::TranslationZ);
    s.MakeFreeAxis(JPH::SixDOFConstraintSettings::RotationX);
    const float pitch = pitchDegrees * kPi / 180.0f, roll = rollDegrees * kPi / 180.0f;
    s.SetLimitedAxis(JPH::SixDOFConstraintSettings::RotationY, -pitch, pitch);
    s.SetLimitedAxis(JPH::SixDOFConstraintSettings::RotationZ, -roll, roll);
    // A greased plate still drags a little as the trailer swings: it keeps the trailer from wagging.
    s.mMaxFriction[JPH::SixDOFConstraintSettings::RotationX] = 1500.0f;

    const JPH::BodyID ids[2] = {tractor, trailer};
    JPH::BodyLockMultiWrite lock(world.system().GetBodyLockInterface(), ids, 2);
    JPH::Body* a = lock.GetBody(0);
    JPH::Body* b = lock.GetBody(1);
    if (a && b) {
        m_joint = static_cast<JPH::SixDOFConstraint*>(s.Create(*a, *b));
        world.system().AddConstraint(m_joint);
    }
}

FifthWheel::~FifthWheel()
{
    m_tractorVehicle.ignoreForWheels(JPH::BodyID());
    m_trailerVehicle.ignoreForWheels(JPH::BodyID());
    if (m_joint)
        m_world.system().RemoveConstraint(m_joint);
    JPH::BodyInterface& bi = m_world.bodies();
    // Each one may already be gone (a body is removed with its car): only touch live ones.
    for (JPH::BodyID id : {m_tractor, m_trailer})
        if (bi.IsAdded(id))
            bi.SetCollisionGroup(id, JPH::CollisionGroup());
}

void letPassUnder(PhysicsWorld& world, Vehicle& tractor, Vehicle& trailer, bool pass)
{
    JPH::BodyInterface& bi = world.bodies();
    if (!bi.IsAdded(tractor.body()) || !bi.IsAdded(trailer.body()))
        return;
    if (!pass) {
        tractor.ignoreForWheels(JPH::BodyID());
        trailer.ignoreForWheels(JPH::BodyID());
        bi.SetCollisionGroup(tractor.body(), JPH::CollisionGroup());
        bi.SetCollisionGroup(trailer.body(), JPH::CollisionGroup());
        return;
    }
    tractor.ignoreForWheels(trailer.body());
    trailer.ignoreForWheels(tractor.body());
    JPH::Ref<JPH::GroupFilterTable> filter = new JPH::GroupFilterTable(3);
    filter->DisableCollision(0, 1);
    filter->DisableCollision(0, 2); // (2: a rider inside either, as above)
    filter->DisableCollision(1, 2);
    const JPH::CollisionGroup::GroupID group = g_nextGroup++;
    bi.SetCollisionGroup(tractor.body(), JPH::CollisionGroup(filter, group, 0));
    bi.SetCollisionGroup(trailer.body(), JPH::CollisionGroup(filter, group, 1));
}

float FifthWheel::articulation() const
{
    const JPH::BodyInterface& bi = m_world.bodies();
    const glm::quat a = toGlm(bi.GetRotation(m_tractor)), b = toGlm(bi.GetRotation(m_trailer));
    const glm::vec3 f = glm::inverse(a) * (b * glm::vec3(0, 0, 1)); // the trailer's nose, seen from the tractor
    return std::atan2(f.x, f.z);
}

float FifthWheel::relativeRoll() const
{
    const JPH::BodyInterface& bi = m_world.bodies();
    const glm::quat a = toGlm(bi.GetRotation(m_tractor)), b = toGlm(bi.GetRotation(m_trailer));
    const glm::vec3 ua = a * glm::vec3(0, 1, 0), ub = b * glm::vec3(0, 1, 0);
    // Lean of the trailer's up about its own length, against the tractor's up.
    const glm::vec3 fb = b * glm::vec3(0, 0, 1);
    const glm::vec3 ra = glm::normalize(ua - fb * glm::dot(ua, fb));
    return std::atan2(glm::dot(glm::cross(ra, ub), fb), glm::dot(ra, ub));
}

TankSlosh::TankSlosh(float liquidMass, float fill, float width, const glm::vec3& centre) : m_centre(centre)
{
    // The first lateral sloshing mode of a part-filled tank (Abramson, NASA SP-106,
    // rectangular-tank form; near enough for an oval road tanker):
    //   omega^2 = (pi g / W) tanh(pi h / W),   m1 / m = 8 W / (pi^3 h) * tanh(pi h / W)
    const float g = 9.81f;
    const float h = std::clamp(fill, 0.05f, 0.98f) * width; // a road tank is about as deep as it is wide
    const float k = std::tanh(kPi * h / width);
    m_omega = std::sqrt(kPi * g / width * k);
    m_mass = liquidMass * std::clamp(8.0f * width / (kPi * kPi * kPi * h) * k, 0.0f, 0.95f);
    // A full tank can't slosh (no free surface); an almost empty one has little to throw.
    const float free = std::clamp((1.0f - fill) / 0.1f, 0.0f, 1.0f);
    m_mass *= free;
    m_limit = 0.5f * width * std::clamp(1.0f - fill, 0.1f, 0.6f) * 1.5f;
    m_zeta = 0.06f; // the shell and the fluid's own drag; lateral baffles are rare
}

void TankSlosh::update(PhysicsWorld& world, JPH::BodyID body, float dt)
{
    if (m_mass <= 0.0f || dt <= 0.0f)
        return;
    JPH::BodyInterface& bi = world.bodies();
    const glm::quat rot = toGlm(bi.GetRotation(body));
    const glm::vec3 vel = toGlm(bi.GetLinearVelocity(body));
    if (!m_primed) {
        m_lastVelocity = vel;
        m_primed = true;
        return;
    }
    const glm::vec3 accel = (vel - m_lastVelocity) / dt;
    m_lastVelocity = vel;
    const glm::vec3 left = rot * glm::vec3(1, 0, 0);
    // What the liquid feels sideways: gravity along a leaning floor, less the tank's own acceleration.
    const float drive = glm::dot(glm::vec3(0.0f, -9.81f, 0.0f) - accel, left);
    const float a = -m_omega * m_omega * m_x - 2.0f * m_zeta * m_omega * m_v + drive;
    m_v += a * dt;
    m_x += m_v * dt;
    if (std::abs(m_x) > m_limit) { // up against the wall: it stops there and runs back down
        m_x = std::copysign(m_limit, m_x);
        if (m_v * m_x > 0.0f)
            m_v *= -0.2f;
    }
    // The body moves the whole load as if it were solid. Correct that for the part that sloshes:
    // its weight sits off to one side, and it pushes on the wall as it surges (relative acceleration).
    const glm::vec3 c = toGlm(JPH::Vec3(bi.GetPosition(body))) + rot * m_centre;
    const glm::vec3 shifted = c + left * m_x;
    bi.AddForce(body, JPH::Vec3(0.0f, -9.81f * m_mass, 0.0f), JPH::RVec3(toJolt(shifted)));
    bi.AddForce(body, JPH::Vec3(0.0f, 9.81f * m_mass, 0.0f), JPH::RVec3(toJolt(c)));
    bi.AddForce(body, toJolt(-left * (m_mass * a)), JPH::RVec3(toJolt(c)));
}

} // namespace redline::physics
