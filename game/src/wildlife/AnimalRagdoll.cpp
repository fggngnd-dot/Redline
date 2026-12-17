#include "AnimalRagdoll.h"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Skeleton/Skeleton.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::wildlife {

using namespace redline::physics;

namespace {

constexpr float deg(float d) { return d * 0.01745329f; }

std::atomic<uint32_t> g_group{1u << 20}; // well clear of the people's ragdoll groups

glm::quat rotationBetween(const glm::vec3& from, const glm::vec3& to)
{
    const glm::vec3 f = glm::normalize(from), t = glm::normalize(to);
    const float c = glm::dot(f, t);
    if (c > 0.9999f)
        return glm::quat(1, 0, 0, 0);
    if (c < -0.9999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), f);
        if (glm::length(axis) < 1e-3f)
            axis = glm::cross(glm::vec3(0, 1, 0), f);
        return glm::angleAxis(3.14159265f, glm::normalize(axis));
    }
    const glm::vec3 axis = glm::cross(f, t);
    const float s = std::sqrt((1.0f + c) * 2.0f);
    return glm::normalize(glm::quat(s * 0.5f, axis.x / s, axis.y / s, axis.z / s));
}

glm::vec3 anyPerpendicular(const glm::vec3& v) { return std::abs(v.y) > 0.7f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0); }

JPH::Ref<JPH::SwingTwistConstraintSettings> joint(const glm::vec3& at, const glm::vec3& boneDir, float cone, float twist,
                                                  float friction)
{
    JPH::Ref<JPH::SwingTwistConstraintSettings> s = new JPH::SwingTwistConstraintSettings;
    s->mSpace = JPH::EConstraintSpace::WorldSpace;
    s->mPosition1 = s->mPosition2 = toJolt(at);
    const glm::vec3 t = glm::normalize(boneDir);
    const glm::vec3 plane = glm::normalize(glm::cross(t, glm::cross(anyPerpendicular(t), t)));
    s->mTwistAxis1 = s->mTwistAxis2 = toJolt(t);
    s->mPlaneAxis1 = s->mPlaneAxis2 = toJolt(plane);
    s->mNormalHalfConeAngle = cone;
    s->mPlaneHalfConeAngle = cone;
    s->mTwistMinAngle = -twist;
    s->mTwistMaxAngle = twist;
    s->mMaxFrictionTorque = friction;
    return s;
}

} // namespace

AnimalRagdollSettings::AnimalRagdollSettings(const AnimalSkeleton& sk)
{
    initializePhysics();
    static const char* const kNames[AnimalBoneCount] = {"pelvis", "chest", "neck", "head", "tail", "ful", "fll", "ffl",
                                                        "fur", "flr", "ffr", "hul", "hll", "hfl", "hur", "hlr", "hfr"};
    m_skeleton = new JPH::Skeleton;
    for (int b = 0; b < AnimalBoneCount; ++b)
        m_skeleton->AddJoint(kNames[b], animalBoneParent(b));
    m_ragdoll = new JPH::RagdollSettings;
    m_ragdoll->mSkeleton = m_skeleton;
    m_ragdoll->mParts.resize(AnimalBoneCount);

    // Share the mass out by volume: most of it in the body.
    std::array<float, AnimalBoneCount> volume{};
    float total = 0.0f;
    for (int b = 0; b < AnimalBoneCount; ++b) {
        const float len = glm::length(sk.end(b) - sk.joint(b));
        const float r = sk.radius(b);
        volume[size_t(b)] = 3.14159f * r * r * (len + 1.33f * r);
        total += volume[size_t(b)];
    }
    for (int b = 0; b < AnimalBoneCount; ++b) {
        JPH::RagdollSettings::Part& part = m_ragdoll->mParts[size_t(b)];
        const glm::vec3 j = sk.joint(b), e = sk.end(b);
        const glm::vec3 along = e - j;
        const float len = glm::length(along);
        const float r = std::max(sk.radius(b) * (isLegBone(b) ? 0.9f : 0.85f), 0.012f);
        JPH::Ref<JPH::Shape> shape;
        if (b == Head || len < r * 0.6f) {
            shape = new JPH::RotatedTranslatedShape(toJolt(along * 0.5f), JPH::Quat::sIdentity(), new JPH::SphereShape(r));
        } else {
            // Capsules lie along Y in Jolt; turn them along the bone.
            const glm::quat turn = rotationBetween({0, 1, 0}, along);
            const float half = std::max(len * 0.5f - r * 0.3f, 0.005f);
            shape = new JPH::RotatedTranslatedShape(toJolt(along * 0.5f), toJolt(turn), new JPH::CapsuleShape(half, r));
        }
        part.SetShape(shape);
        part.mPosition = toJolt(j);
        part.mRotation = JPH::Quat::sIdentity();
        part.mMotionType = JPH::EMotionType::Dynamic;
        part.mObjectLayer = Layers::Ragdoll;
        part.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        part.mMassPropertiesOverride.mMass = std::max(0.05f, sk.mass() * volume[size_t(b)] / total);
        part.mFriction = 0.85f;
        part.mRestitution = 0.02f;
        part.mLinearDamping = 0.08f;
        part.mAngularDamping = 0.7f;
        part.mMotionQuality = JPH::EMotionQuality::LinearCast;
        const int parent = animalBoneParent(b);
        if (parent < 0)
            continue;
        const float friction = 0.6f * sk.mass() * volume[size_t(b)] / total * sk.size();
        float cone = deg(45.0f), twist = deg(15.0f);
        switch (b) {
        case Chest: cone = deg(18.0f); twist = deg(10.0f); break;
        case Neck: cone = deg(50.0f); twist = deg(20.0f); break;
        case Head: cone = deg(40.0f); twist = deg(25.0f); break;
        case Tail: cone = deg(60.0f); twist = deg(10.0f); break;
        default:
            cone = (b == FrontUpperL || b == FrontUpperR || b == HindUpperL || b == HindUpperR) ? deg(55.0f) : deg(60.0f);
            twist = deg(8.0f);
            break;
        }
        part.mToParent = joint(j, len > 1e-4f ? along : glm::vec3(0, -1, 0), cone, twist, friction);
    }
    m_ragdoll->Stabilize();
    std::array<JPH::Mat44, AnimalBoneCount> rest;
    for (int b = 0; b < AnimalBoneCount; ++b)
        rest[size_t(b)] = JPH::Mat44::sTranslation(toJolt(sk.joint(b)));
    m_ragdoll->DisableParentChildCollisions(rest.data(), 0.02f * sk.size());
    m_ragdoll->CalculateBodyIndexToConstraintIndex();
    m_ragdoll->CalculateConstraintIndexToBodyIdxPair();
}

AnimalRagdoll::AnimalRagdoll(PhysicsWorld& world, const AnimalRagdollSettings& settings) : m_world(world), m_settings(settings) {}

AnimalRagdoll::~AnimalRagdoll()
{
    if (m_ragdoll) {
        m_ragdoll->RemoveFromPhysicsSystem();
        m_ragdoll = nullptr;
    }
}

void AnimalRagdoll::activate(const AnimalBones& bones, const glm::vec3& velocity)
{
    if (m_ragdoll) {
        m_ragdoll->RemoveFromPhysicsSystem();
        m_ragdoll = nullptr;
    }
    m_ragdoll = m_settings.settings()->CreateRagdoll(JPH::CollisionGroup::GroupID(g_group++), 0, &m_world.system());
    std::array<JPH::Mat44, AnimalBoneCount> m;
    for (int b = 0; b < AnimalBoneCount; ++b)
        m[size_t(b)] = JPH::Mat44::sRotationTranslation(toJolt(glm::normalize(bones[size_t(b)].rotation)), toJolt(bones[size_t(b)].position));
    m_ragdoll->SetPose(JPH::RVec3::sZero(), m.data());
    m_ragdoll->AddToPhysicsSystem(JPH::EActivation::Activate);
    m_ragdoll->SetLinearVelocity(toJolt(velocity));
}

void AnimalRagdoll::read(AnimalBones& out) const
{
    if (!m_ragdoll)
        return;
    JPH::RVec3 root;
    std::array<JPH::Mat44, AnimalBoneCount> m;
    m_ragdoll->GetPose(root, m.data());
    for (int b = 0; b < AnimalBoneCount; ++b) {
        out[size_t(b)].position = toGlm(root + m[size_t(b)].GetTranslation());
        out[size_t(b)].rotation = glm::normalize(toGlm(m[size_t(b)].GetQuaternion()));
    }
}

void AnimalRagdoll::addImpulse(int bone, const glm::vec3& impulse, const glm::vec3& point)
{
    if (!m_ragdoll || bone < 0 || bone >= AnimalBoneCount)
        return;
    m_world.bodies().AddImpulse(m_ragdoll->GetBodyID(bone), toJolt(impulse), toJolt(point));
}

float AnimalRagdoll::speed() const
{
    float best = 0.0f;
    if (m_ragdoll)
        for (int b = 0; b < AnimalBoneCount; ++b)
            best = std::max(best, glm::length(toGlm(m_world.bodies().GetLinearVelocity(m_ragdoll->GetBodyID(b)))));
    return best;
}

bool AnimalRagdoll::asleep() const { return !m_ragdoll || !m_ragdoll->IsActive(); }

int AnimalRagdoll::boneOf(const JPH::BodyID& id) const
{
    if (!m_ragdoll)
        return -1;
    for (int b = 0; b < int(m_ragdoll->GetBodyCount()); ++b)
        if (m_ragdoll->GetBodyID(b) == id)
            return b;
    return -1;
}

} // namespace sandbox::wildlife
