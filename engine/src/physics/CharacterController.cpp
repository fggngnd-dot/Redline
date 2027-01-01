#include "redline/physics/CharacterController.h"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>

#include <cfloat>
#include <cmath>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline::physics {

namespace {
// A capsule standing on the feet (the position is the bottom of the capsule), `height` tall, head to toe.
JPH::RefConst<JPH::Shape> standingCapsule(float height, float radius)
{
    const float halfHeight = std::max(0.5f * height - radius, 0.05f);
    return JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, halfHeight + radius, 0), JPH::Quat::sIdentity(),
                                               new JPH::CapsuleShape(halfHeight, radius))
        .Create()
        .Get();
}
// The thinner rigid copy: 0.9 of the radius, on the same sphere centres.
JPH::RefConst<JPH::Shape> innerCapsule(float height, float radius)
{
    const float halfHeight = std::max(0.5f * height - radius, 0.05f);
    return JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, halfHeight + radius, 0), JPH::Quat::sIdentity(),
                                               new JPH::CapsuleShape(halfHeight, radius * 0.9f))
        .Create()
        .Get();
}
} // namespace

CharacterController::CharacterController(PhysicsWorld& world, const CharacterSettings& settings, const glm::vec3& feet)
    : m_world(world), m_settings(settings), m_height(settings.height), m_radius(settings.radius)
{
    JPH::RefConst<JPH::Shape> shape = standingCapsule(settings.height, settings.radius);
    // A slightly thinner copy that props and ragdolls bump into (its spheres on the same centres).
    JPH::RefConst<JPH::Shape> inner = innerCapsule(settings.height, settings.radius);

    JPH::Ref<JPH::CharacterVirtualSettings> s = new JPH::CharacterVirtualSettings;
    s->mShape = shape;
    s->mInnerBodyShape = inner;
    s->mInnerBodyLayer = Layers::Character;
    s->mMass = settings.mass;
    s->mMaxStrength = settings.pushStrength;
    s->mMaxSlopeAngle = settings.maxSlopeDegrees * 3.14159265f / 180.0f;
    s->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -settings.radius); // only the bottom sphere counts as "feet"
    s->mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
    s->mCharacterPadding = 0.02f;
    s->mPenetrationRecoverySpeed = 1.0f;
    s->mPredictiveContactDistance = 0.1f;
    m_character = new JPH::CharacterVirtual(s, toJolt(feet), JPH::Quat::sIdentity(), 0, &m_world.system());
    m_character->SetListener(this);
}

bool CharacterController::setHeight(float height)
{
    const float radius = m_radius;
    height = std::max(height, 2.0f * radius + 0.1f);
    if (std::abs(height - m_height) < 1e-3f)
        return true;
    const JPH::PhysicsSystem& sys = m_world.system();
    struct Skip final : JPH::BodyFilter {
        const std::vector<JPH::BodyID>& ids;
        explicit Skip(const std::vector<JPH::BodyID>& i) : ids(i) {}
        bool ShouldCollide(const JPH::BodyID& id) const override { return std::find(ids.begin(), ids.end(), id) == ids.end(); }
    } skip(m_ignored);
    // Shrinking always fits; growing only where nothing is in the way (a little more than the padding).
    const float maxPenetration = height <= m_height ? FLT_MAX : 1.5f * m_character->GetCharacterPadding();
    JPH::RefConst<JPH::Shape> shape = standingCapsule(height, radius);
    if (!m_character->SetShape(shape, maxPenetration, sys.GetDefaultBroadPhaseLayerFilter(Layers::Character),
                               sys.GetDefaultLayerFilter(Layers::Character), skip, {}, m_world.tempAllocator()))
        return false;
    m_character->SetInnerBodyShape(innerCapsule(height, radius));
    m_height = height;
    return true;
}

CharacterController::~CharacterController()
{
    if (m_character)
        m_character->SetListener(nullptr);
}

void CharacterController::OnContactAdded(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact,
                                         JPH::CharacterContactSettings& io)
{
    io.mCanPushCharacter = true;
    io.mCanReceiveImpulses = true;
    if (contact.mMotionTypeB != JPH::EMotionType::Dynamic)
        return;
    // The deck we're standing on (a boat's console, its rail) moves with us: it can't come at us like a car.
    if (contact.mBodyB == m_character->GetGroundBodyID())
        return;
    // How hard is this thing coming at us? (Its speed toward us, times its mass.)
    // Only the thing's own speed toward us counts (less however fast we're getting out of its way): walking
    // into a parked car must not read as the car hitting us at walking pace with all its 1.5 tonnes.
    const glm::vec3 v = toGlm(contact.mLinearVelocity);
    const glm::vec3 n = toGlm(contact.mContactNormal); // points toward the character
    const float closing = glm::dot(v, n) - std::max(glm::dot(velocity(), n), 0.0f);
    // A person can't take up more than a body's worth of a car's momentum: the rest is the car pushing on.
    const float mass = std::min(float(contact.mUserData) / 1000.0f, 150.0f);
    const float momentum = std::max(closing, 0.0f) * mass;
    if (momentum > m_hitMomentum) {
        m_hitMomentum = momentum;
        m_hitDirection = glm::length(v) > 1e-4f ? glm::normalize(v) : n;
    }
}

void CharacterController::update(float dt, const glm::vec3& velocity)
{
    m_hitMomentum = 0.0f;
    m_character->SetLinearVelocity(toJolt(velocity));
    JPH::CharacterVirtual::ExtendedUpdateSettings ext;
    ext.mStickToFloorStepDown = JPH::Vec3(0, -0.5f, 0);
    ext.mWalkStairsStepUp = JPH::Vec3(0, m_settings.stepHeight, 0);
    const JPH::PhysicsSystem& sys = m_world.system();
    struct Skip final : JPH::BodyFilter {
        const std::vector<JPH::BodyID>& ids;
        explicit Skip(const std::vector<JPH::BodyID>& i) : ids(i) {}
        bool ShouldCollide(const JPH::BodyID& id) const override { return std::find(ids.begin(), ids.end(), id) == ids.end(); }
    } skip(m_ignored);
    m_character->ExtendedUpdate(dt, sys.GetGravity(), ext,
                                sys.GetDefaultBroadPhaseLayerFilter(Layers::Character),
                                sys.GetDefaultLayerFilter(Layers::Character), skip, {}, m_world.tempAllocator());
}

glm::vec3 CharacterController::position() const { return toGlm(m_character->GetPosition()); }
glm::vec3 CharacterController::velocity() const { return toGlm(m_character->GetLinearVelocity()); }
glm::vec3 CharacterController::groundVelocity() const { return toGlm(m_character->GetGroundVelocity()); }
JPH::BodyID CharacterController::groundBody() const
{
    return onGround() || onSteepGround() ? m_character->GetGroundBodyID() : JPH::BodyID();
}

bool CharacterController::onGround() const
{
    return m_character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

bool CharacterController::onSteepGround() const
{
    return m_character->GetGroundState() == JPH::CharacterBase::EGroundState::OnSteepGround;
}

void CharacterController::teleport(const glm::vec3& feet)
{
    m_character->SetPosition(toJolt(feet));
    m_character->SetLinearVelocity(JPH::Vec3::sZero());
    const JPH::PhysicsSystem& sys = m_world.system();
    m_character->RefreshContacts(sys.GetDefaultBroadPhaseLayerFilter(Layers::Character),
                                 sys.GetDefaultLayerFilter(Layers::Character), {}, {}, m_world.tempAllocator());
}

void CharacterController::shift(const glm::vec3& feet)
{
    m_character->SetPosition(toJolt(feet));
}

void CharacterController::setVelocity(const glm::vec3& v) { m_character->SetLinearVelocity(toJolt(v)); }

void CharacterController::park(const glm::vec3& near)
{
    m_character->SetPosition(toJolt(near - glm::vec3(0.0f, 60.0f, 0.0f)));
    m_character->SetLinearVelocity(JPH::Vec3::sZero());
}

bool CharacterController::setRadius(float radius)
{
    if (std::abs(radius - m_radius) < 1e-4f)
        return true;
    const JPH::PhysicsSystem& sys = m_world.system();
    struct Skip final : JPH::BodyFilter {
        const std::vector<JPH::BodyID>& ids;
        explicit Skip(const std::vector<JPH::BodyID>& i) : ids(i) {}
        bool ShouldCollide(const JPH::BodyID& id) const override { return std::find(ids.begin(), ids.end(), id) == ids.end(); }
    } skip(m_ignored);
    // (Still the person's height head to toe, or stooped (setHeight), its bottom still at the feet.)
    JPH::RefConst<JPH::Shape> shape = standingCapsule(m_height, radius);
    // Narrowing always fits; widening only where nothing is in the way.
    const float maxPenetration = radius < m_radius ? FLT_MAX : 0.01f;
    if (!m_character->SetShape(shape, maxPenetration, sys.GetDefaultBroadPhaseLayerFilter(Layers::Character),
                               sys.GetDefaultLayerFilter(Layers::Character), skip, {}, m_world.tempAllocator()))
        return false;
    m_character->SetInnerBodyShape(innerCapsule(m_height, radius));
    m_radius = radius;
    return true;
}

JPH::BodyID CharacterController::innerBody() const
{
    return m_character ? m_character->GetInnerBodyID() : JPH::BodyID();
}

} // namespace redline::physics
