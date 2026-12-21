#include "redline/physics/Humanoid.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Skeleton/SkeletonPose.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline::physics {

namespace {

constexpr float kReferenceHeight = 1.78f;
constexpr float kPi = 3.14159265f;
constexpr float deg(float d) { return d * kPi / 180.0f; }

// The body of a 1.78 m, 75 kg adult. Joint positions are measured off the
// MakeHuman base mesh (CC0; the same body the game draws), so the skeleton
// and the skin agree: hips at 54% of height, shoulders at 81%, and the gentle
// S-curve of a real spine (the z offsets).
const HumanoidBoneInfo kBones[BoneCount] = {
    //  name         parent      offset from parent            direction       len    radius  mass
    {"pelvis",      -1,        {0.0f, 0.955f, 0.0f},          {0, 1, 0},      0.09f, 0.12f,  11.0f},
    {"spine",       Pelvis,    {0.0f, 0.089f, -0.033f},       {0, 1, 0},      0.27f, 0.11f,  9.0f},
    {"chest",       Spine,     {0.0f, 0.274f, -0.021f},       {0, 1, 0},      0.21f, 0.12f,  15.0f},
    {"head",        Chest,     {0.0f, 0.212f, 0.062f},        {0, 1, 0},      0.25f, 0.105f, 5.5f},
    {"upperarm_l",  Chest,     {0.192f, 0.105f, 0.069f},      {0, -1, 0},     0.26f, 0.048f, 2.2f},
    {"forearm_l",   UpperArmL, {0.0f, -0.259f, 0.0f},         {0, -1, 0},     0.44f, 0.040f, 1.8f},
    {"upperarm_r",  Chest,     {-0.192f, 0.105f, 0.069f},     {0, -1, 0},     0.26f, 0.048f, 2.2f},
    {"forearm_r",   UpperArmR, {0.0f, -0.259f, 0.0f},         {0, -1, 0},     0.44f, 0.040f, 1.8f},
    {"thigh_l",     Pelvis,    {0.112f, -0.006f, -0.011f},    {0, -1, 0},     0.44f, 0.072f, 9.0f},
    {"shin_l",      ThighL,    {0.0f, -0.438f, 0.0f},         {0, -1, 0},     0.44f, 0.052f, 4.0f},
    {"foot_l",      ShinL,     {0.0f, -0.443f, 0.0f},         {0, 0, 1},      0.24f, 0.045f, 1.2f},
    {"thigh_r",     Pelvis,    {-0.112f, -0.006f, -0.011f},   {0, -1, 0},     0.44f, 0.072f, 9.0f},
    {"shin_r",      ThighR,    {0.0f, -0.438f, 0.0f},         {0, -1, 0},     0.44f, 0.052f, 4.0f},
    {"foot_r",      ShinR,     {0.0f, -0.443f, 0.0f},         {0, 0, 1},      0.24f, 0.045f, 1.2f},
};

float referenceMass()
{
    float m = 0.0f;
    for (const HumanoidBoneInfo& b : kBones)
        m += b.mass;
    return m;
}

// Mass of a bone and everything hanging off it.
float subtreeMass(int bone)
{
    float m = kBones[bone].mass;
    for (int b = bone + 1; b < BoneCount; ++b)
        if (kBones[b].parent == bone)
            m += subtreeMass(b);
    return m;
}

// The shortest rotation that turns direction a into direction b.
glm::quat rotationBetween(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 axis = glm::cross(a, b);
    const float len = glm::length(axis);
    const float angle = std::atan2(len, glm::dot(a, b));
    if (len < 1e-6f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::angleAxis(angle, axis / len);
}

glm::vec3 perpendicular(const glm::vec3& v)
{
    return std::abs(v.y) > 0.7f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
}

// A ball-and-socket joint (shoulder, hip, neck...). The limb may swing
// within a cone around `coneCenter` and twist about itself.
JPH::Ref<JPH::SwingTwistConstraintSettings> swingTwist(const glm::vec3& joint, const glm::vec3& boneDir,
                                                       const glm::vec3& coneCenter, float halfCone, float twist,
                                                       float friction)
{
    JPH::Ref<JPH::SwingTwistConstraintSettings> s = new JPH::SwingTwistConstraintSettings;
    s->mSpace = JPH::EConstraintSpace::WorldSpace;
    s->mPosition1 = s->mPosition2 = toJolt(joint);
    const glm::vec3 twist2 = glm::normalize(boneDir);
    const glm::vec3 twist1 = glm::normalize(coneCenter);
    const glm::vec3 plane2 = glm::normalize(glm::cross(twist2, glm::cross(perpendicular(twist2), twist2)));
    const glm::vec3 plane1 = rotationBetween(twist2, twist1) * plane2;
    s->mTwistAxis1 = toJolt(twist1);
    s->mPlaneAxis1 = toJolt(plane1);
    s->mTwistAxis2 = toJolt(twist2);
    s->mPlaneAxis2 = toJolt(plane2);
    s->mNormalHalfConeAngle = halfCone;
    s->mPlaneHalfConeAngle = halfCone;
    s->mTwistMinAngle = -twist;
    s->mTwistMaxAngle = twist;
    s->mMaxFrictionTorque = friction;
    s->mSwingMotorSettings = JPH::MotorSettings(6.0f, 1.0f);
    s->mTwistMotorSettings = JPH::MotorSettings(6.0f, 1.0f);
    return s;
}

// A hinge (knee, elbow): bends one way about the model's X axis.
JPH::Ref<JPH::HingeConstraintSettings> hinge(const glm::vec3& joint, const glm::vec3& boneDir, float minAngle,
                                             float maxAngle, float friction)
{
    JPH::Ref<JPH::HingeConstraintSettings> s = new JPH::HingeConstraintSettings;
    s->mSpace = JPH::EConstraintSpace::WorldSpace;
    s->mPoint1 = s->mPoint2 = toJolt(joint);
    s->mHingeAxis1 = s->mHingeAxis2 = JPH::Vec3::sAxisX();
    s->mNormalAxis1 = s->mNormalAxis2 = toJolt(glm::normalize(boneDir));
    s->mLimitsMin = minAngle;
    s->mLimitsMax = maxAngle;
    s->mMaxFrictionTorque = friction;
    s->mMotorSettings = JPH::MotorSettings(6.0f, 1.0f);
    return s;
}

std::atomic<uint32_t> g_nextRagdollGroup{1};

} // namespace

// Knees bend backward and elbows forward: a positive rotation about +X
// swings a downward bone backward (toward -Z).
constexpr float kKneeMin = deg(-2.0f), kKneeMax = deg(145.0f);
constexpr float kElbowMin = deg(-150.0f), kElbowMax = deg(2.0f);

const HumanoidBoneInfo& humanoidBone(int bone) { return kBones[bone]; }

float HumanoidRig::boneMass(int bone) const { return kBones[bone].mass * (m_mass / referenceMass()); }

HumanoidRig::HumanoidRig(float heightMetres, float massKg, const BodyProportions* body)
    : m_height(heightMetres), m_scale(heightMetres / kReferenceHeight), m_mass(massKg)
{
    initializePhysics();
    // This person's bones: their own measured build, or the average body scaled to their height.
    m_measured = body && body->valid;
    for (int b = 0; b < BoneCount; ++b) {
        m_offsets[size_t(b)] = m_measured ? body->offset[size_t(b)] : kBones[b].offset * m_scale;
        m_lengths[size_t(b)] = m_measured ? body->length[size_t(b)] : kBones[b].length * m_scale;
        m_girth[size_t(b)] = m_measured ? std::clamp(body->girth[size_t(b)], 0.6f, 2.2f) : 1.0f;
    }
    if (m_measured) {
        m_torso = body->torso;
        m_thighSpread = body->thighSpread;
    } else {
        // The average body's slices (measured off the default MakeHuman body at 1.78 m,
        // the one this table's joints come from): hips, waist, belly, lower chest.
        const TorsoSection avg[4] = {{Pelvis, -0.04f, 0.180f, 0.123f, 0.103f},
                                     {Spine, 0.03f, 0.150f, 0.167f, 0.029f},
                                     {Spine, 0.14f, 0.150f, 0.169f, 0.035f},
                                     {Spine, 0.22f, 0.170f, 0.177f, 0.049f}};
        for (int i = 0; i < 4; ++i) {
            m_torso[size_t(i)] = avg[i];
            m_torso[size_t(i)].height *= m_scale;
            m_torso[size_t(i)].halfWidth *= m_scale;
            m_torso[size_t(i)].front *= m_scale;
            m_torso[size_t(i)].back *= m_scale;
        }
    }
    // Rest-pose joints, parents first (the table is ordered that way).
    for (int b = 0; b < BoneCount; ++b) {
        const HumanoidBoneInfo& info = kBones[b];
        m_restJoints[size_t(b)] = (info.parent < 0 ? glm::vec3(0.0f) : m_restJoints[size_t(info.parent)]) + m_offsets[size_t(b)];
    }
    m_legLength = std::abs(m_offsets[ShinL].y) + std::abs(m_offsets[FootL].y);

    m_skeleton = new JPH::Skeleton;
    for (const HumanoidBoneInfo& info : kBones)
        m_skeleton->AddJoint(info.name, info.parent);

    // --- The ragdoll ---
    const float s = m_scale;
    const float massScale = massKg / referenceMass();
    m_ragdoll = new JPH::RagdollSettings;
    m_ragdoll->mSkeleton = m_skeleton;
    m_ragdoll->mParts.resize(BoneCount);
    for (int b = 0; b < BoneCount; ++b) {
        const HumanoidBoneInfo& info = kBones[b];
        const glm::vec3 joint = m_restJoints[size_t(b)];
        JPH::RagdollSettings::Part& part = m_ragdoll->mParts[size_t(b)];

        // Collision shape around the bone, in the bone's own space (joint at 0).
        JPH::Ref<JPH::Shape> shape;
        const JPH::Quat alongX = JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 0.5f * kPi);
        switch (b) {
        case Pelvis: // hips: a wide capsule
            shape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, -0.02f * s, 0), alongX,
                                                    new JPH::CapsuleShape(0.06f * s * std::sqrt(m_girth[b]), 0.11f * s * m_girth[b]));
            break;
        case Spine: // belly
            shape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, 0.10f * s, 0), alongX,
                                                    new JPH::CapsuleShape(0.055f * s * std::sqrt(m_girth[b]), 0.105f * s * m_girth[b]));
            break;
        case Chest: // ribcage and shoulders
            shape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, 0.13f * s, 0), alongX,
                                                    new JPH::CapsuleShape(0.07f * s * std::sqrt(m_girth[b]), 0.12f * s * m_girth[b]));
            break;
        case Head:
            shape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, 0.165f * s, 0.01f * s), JPH::Quat::sIdentity(), new JPH::SphereShape(0.105f * s));
            break;
        case FootL:
        case FootR: // a shoe-sized box from the heel to the toes
            shape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, -0.04f * s, 0.07f * s), JPH::Quat::sIdentity(),
                                                    new JPH::BoxShape(JPH::Vec3(0.05f, 0.04f, 0.12f) * s, 0.02f * s));
            break;
        default: { // a limb: a capsule from the joint along the bone
            const float len = m_lengths[size_t(b)], r = info.radius * s * m_girth[size_t(b)];
            const float half = std::max(len * 0.5f - r, 0.01f);
            shape = new JPH::RotatedTranslatedShape(toJolt(info.boneDirection * (len * 0.5f)), JPH::Quat::sIdentity(),
                                                    new JPH::CapsuleShape(half, r));
        }
        }
        part.SetShape(shape);
        part.mPosition = toJolt(joint);
        part.mRotation = JPH::Quat::sIdentity();
        part.mMotionType = JPH::EMotionType::Dynamic;
        part.mObjectLayer = Layers::Ragdoll;
        part.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        part.mMassPropertiesOverride.mMass = info.mass * massScale;
        part.mFriction = 0.75f;
        part.mRestitution = 0.05f;
        part.mLinearDamping = 0.05f;
        part.mAngularDamping = 0.6f;
        part.mMotionQuality = JPH::EMotionQuality::LinearCast; // no falling through thin floors at speed

        if (info.parent < 0)
            continue;
        // Joint "muscle tone": a little friction so limbs don't flop like rope.
        const float friction = 0.9f * info.mass * massScale * s;
        const float side = joint.x > 0.0f ? 1.0f : -1.0f;
        switch (b) {
        case Spine:
            part.mToParent = swingTwist(joint, {0, 1, 0}, {0, 1, 0}, deg(22), deg(20), friction * 3.0f);
            break;
        case Chest:
            part.mToParent = swingTwist(joint, {0, 1, 0}, {0, 1, 0}, deg(20), deg(20), friction * 3.0f);
            break;
        case Head:
            part.mToParent = swingTwist(joint, {0, 1, 0}, {0, 1, 0.15f}, deg(40), deg(60), friction * 2.0f);
            break;
        case UpperArmL:
        case UpperArmR: // shoulder: a wide cone pointing out, forward and down
            part.mToParent = swingTwist(joint, {0, -1, 0}, {0.6f * side, -0.6f, 0.45f}, deg(80), deg(50), friction);
            break;
        case ForeArmL:
        case ForeArmR:
            part.mToParent = hinge(joint, {0, -1, 0}, kElbowMin, kElbowMax, friction);
            break;
        case ThighL:
        case ThighR: // hip: legs swing forward much further than back
            part.mToParent = swingTwist(joint, {0, -1, 0}, {0.15f * side, -1.0f, 0.85f}, deg(57), deg(30), friction);
            break;
        case ShinL:
        case ShinR:
            part.mToParent = hinge(joint, {0, -1, 0}, kKneeMin, kKneeMax, friction);
            break;
        case FootL:
        case FootR:
            part.mToParent = swingTwist(joint, {0, 0, 1}, {0, 0, 1}, deg(30), deg(12), friction);
            break;
        default: break;
        }
    }

    m_ragdoll->Stabilize();
    std::array<JPH::Mat44, BoneCount> rest;
    for (int b = 0; b < BoneCount; ++b)
        rest[size_t(b)] = JPH::Mat44::sTranslation(toJolt(m_restJoints[size_t(b)]));
    // Neighbouring parts that already touch at rest (e.g. hands and hips)
    // don't collide with each other; everything else does.
    m_ragdoll->DisableParentChildCollisions(rest.data(), 0.015f * s);
    m_ragdoll->CalculateBodyIndexToConstraintIndex();
    m_ragdoll->CalculateConstraintIndexToBodyIdxPair();
}

void HumanoidRig::poseToWorld(const HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing,
                              std::array<BoneTransform, BoneCount>& out) const
{
    for (int b = 0; b < BoneCount; ++b) {
        const HumanoidBoneInfo& info = kBones[b];
        BoneTransform& t = out[size_t(b)];
        if (info.parent < 0) {
            t.position = feet + facing * (m_restJoints[size_t(b)] + pose.pelvisOffset);
            t.rotation = facing * pose.local[size_t(b)];
        } else {
            const BoneTransform& p = out[size_t(info.parent)];
            t.position = p.position + p.rotation * m_offsets[size_t(b)];
            t.rotation = p.rotation * pose.local[size_t(b)];
        }
    }
}

void HumanoidRig::worldToPose(const std::array<BoneTransform, BoneCount>& world, HumanoidPose& out) const
{
    out.pelvisOffset = glm::vec3(0.0f);
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = kBones[b].parent;
        out.local[size_t(b)] = parent < 0 ? world[size_t(b)].rotation
                                          : glm::normalize(glm::inverse(world[size_t(parent)].rotation) * world[size_t(b)].rotation);
    }
}

// ---------------------------------------------------------------------------

HumanoidRagdoll::HumanoidRagdoll(PhysicsWorld& world, const HumanoidRig& rig) : m_world(world), m_rig(rig) {}

HumanoidRagdoll::~HumanoidRagdoll() { deactivate(); }

void HumanoidRagdoll::activate(const std::array<BoneTransform, BoneCount>& world, const glm::vec3& velocity)
{
    deactivate();
    m_ragdoll = m_rig.ragdollSettings()->CreateRagdoll(JPH::CollisionGroup::GroupID(g_nextRagdollGroup++), 0,
                                                       &m_world.system());
    std::array<JPH::Mat44, BoneCount> matrices;
    for (int b = 0; b < BoneCount; ++b)
        matrices[size_t(b)] = JPH::Mat44::sRotationTranslation(toJolt(glm::normalize(world[size_t(b)].rotation)),
                                                               toJolt(world[size_t(b)].position));
    m_ragdoll->SetPose(JPH::RVec3::sZero(), matrices.data());
    m_ragdoll->AddToPhysicsSystem(JPH::EActivation::Activate);
    m_ragdoll->SetLinearVelocity(toJolt(velocity));
    m_active = true;
    m_motorsOn = false;
    for (int b = 1; b < BoneCount; ++b)
        if ((m_severed >> b) & 1u)
            sever(b);
}

void HumanoidRagdoll::deactivate()
{
    if (m_ragdoll) {
        m_ragdoll->RemoveFromPhysicsSystem();
        m_ragdoll = nullptr; // destroys its bodies and constraints
    }
    m_active = false;
    m_motorsOn = false;
}

void HumanoidRagdoll::read(std::array<BoneTransform, BoneCount>& out) const
{
    if (!m_ragdoll)
        return;
    JPH::RVec3 root;
    std::array<JPH::Mat44, BoneCount> matrices;
    m_ragdoll->GetPose(root, matrices.data());
    for (int b = 0; b < BoneCount; ++b) {
        out[size_t(b)].position = toGlm(root + matrices[size_t(b)].GetTranslation());
        out[size_t(b)].rotation = glm::normalize(toGlm(matrices[size_t(b)].GetQuaternion()));
    }
}

void HumanoidRagdoll::driveToward(const HumanoidPose& pose, float strength)
{
    if (!m_ragdoll)
        return;
    if (strength <= 0.0f) {
        goLimp();
        return;
    }
    const JPH::RagdollSettings& settings = *m_rig.ragdollSettings();
    const float massScale = m_rig.mass() / referenceMass();
    for (int b = 1; b < BoneCount; ++b) {
        const int ci = settings.GetConstraintIndexForBodyIndex(b);
        if (ci < 0)
            continue;
        // Muscles strong enough to move the arms and head about, but never
        // strong enough for the legs and spine to hold the body up: a
        // knocked-down person must still fall over.
        float share = 1.0f;
        switch (b) {
        case UpperArmL: case UpperArmR: case ForeArmL: case ForeArmR: share = 2.0f; break;
        case Head: share = 1.2f; break;
        case Spine: case Chest: share = 0.35f; break;
        default: share = 0.25f; break; // hips, knees, ankles
        }
        const float torque = strength * share * 9.81f * subtreeMass(b) * massScale * 0.3f * m_rig.scale();
        JPH::TwoBodyConstraint* c = m_ragdoll->GetConstraint(ci);
        if (c->GetSubType() == JPH::EConstraintSubType::SwingTwist) {
            auto* st = static_cast<JPH::SwingTwistConstraint*>(c);
            st->GetSwingMotorSettings().SetTorqueLimit(torque);
            st->GetTwistMotorSettings().SetTorqueLimit(torque);
        } else if (c->GetSubType() == JPH::EConstraintSubType::Hinge) {
            static_cast<JPH::HingeConstraint*>(c)->GetMotorSettings().SetTorqueLimit(torque);
        }
    }
    JPH::SkeletonPose target;
    target.SetSkeleton(m_rig.skeleton());
    for (int b = 0; b < BoneCount; ++b)
        target.GetJoint(b).mRotation = toJolt(glm::normalize(pose.local[size_t(b)]));
    m_ragdoll->DriveToPoseUsingMotors(target);
    if (!m_motorsOn)
        m_ragdoll->Activate();
    m_motorsOn = true;
}

void HumanoidRagdoll::drive(const HumanoidPose& pose, const std::array<float, BoneCount>& torque,
                            const std::array<float, BoneCount>& frequency)
{
    if (!m_ragdoll)
        return;
    const JPH::RagdollSettings& settings = *m_rig.ragdollSettings();
    for (int b = 1; b < BoneCount; ++b) {
        const int ci = settings.GetConstraintIndexForBodyIndex(b);
        if (ci < 0)
            continue;
        const float t = std::max(torque[size_t(b)], 0.0f);
        const float hz = std::clamp(frequency[size_t(b)], 0.5f, 40.0f);
        JPH::TwoBodyConstraint* c = m_ragdoll->GetConstraint(ci);
        if (c->GetSubType() == JPH::EConstraintSubType::SwingTwist) {
            auto* st = static_cast<JPH::SwingTwistConstraint*>(c);
            for (JPH::MotorSettings* m : {&st->GetSwingMotorSettings(), &st->GetTwistMotorSettings()}) {
                m->SetTorqueLimit(t);
                m->mSpringSettings.mFrequency = hz;
                m->mSpringSettings.mDamping = 1.0f;
            }
        } else if (c->GetSubType() == JPH::EConstraintSubType::Hinge) {
            JPH::MotorSettings& m = static_cast<JPH::HingeConstraint*>(c)->GetMotorSettings();
            m.SetTorqueLimit(t);
            m.mSpringSettings.mFrequency = hz;
            m.mSpringSettings.mDamping = 1.0f;
        }
    }
    JPH::SkeletonPose target;
    target.SetSkeleton(m_rig.skeleton());
    for (int b = 0; b < BoneCount; ++b)
        target.GetJoint(b).mRotation = toJolt(glm::normalize(pose.local[size_t(b)]));
    m_ragdoll->DriveToPoseUsingMotors(target);
    if (!m_motorsOn)
        m_ragdoll->Activate();
    m_motorsOn = true;
}

void HumanoidRagdoll::addForce(int bone, const glm::vec3& force)
{
    if (m_ragdoll)
        m_world.bodies().AddForce(m_ragdoll->GetBodyID(bone), toJolt(force));
}

void HumanoidRagdoll::addTorque(int bone, const glm::vec3& torque)
{
    if (m_ragdoll)
        m_world.bodies().AddTorque(m_ragdoll->GetBodyID(bone), toJolt(torque));
}

void HumanoidRagdoll::addImpulseAt(int bone, const glm::vec3& impulse, const glm::vec3& point)
{
    if (m_ragdoll)
        m_world.bodies().AddImpulse(m_ragdoll->GetBodyID(bone), toJolt(impulse), JPH::RVec3(point.x, point.y, point.z));
}

glm::vec3 HumanoidRagdoll::angularVelocity(int bone) const
{
    return m_ragdoll ? toGlm(m_world.bodies().GetAngularVelocity(m_ragdoll->GetBodyID(bone))) : glm::vec3(0.0f);
}

BoneTransform HumanoidRagdoll::boneTransform(int bone) const
{
    BoneTransform t;
    if (!m_ragdoll)
        return t;
    JPH::RVec3 pos;
    JPH::Quat rot;
    m_world.bodies().GetPositionAndRotation(m_ragdoll->GetBodyID(bone), pos, rot);
    t.position = glm::vec3(float(pos.GetX()), float(pos.GetY()), float(pos.GetZ()));
    t.rotation = glm::normalize(toGlm(rot));
    return t;
}

glm::vec3 HumanoidRagdoll::centerOfMass() const
{
    if (!m_ragdoll)
        return glm::vec3(0.0f);
    glm::vec3 sum(0.0f);
    float mass = 0.0f;
    for (int b = 0; b < BoneCount; ++b) {
        const float m = m_rig.boneMass(b);
        sum += toGlm(JPH::Vec3(m_world.bodies().GetCenterOfMassPosition(m_ragdoll->GetBodyID(b)))) * m;
        mass += m;
    }
    return sum / mass;
}

glm::vec3 HumanoidRagdoll::centerOfMassVelocity() const
{
    if (!m_ragdoll)
        return glm::vec3(0.0f);
    glm::vec3 sum(0.0f);
    float mass = 0.0f;
    for (int b = 0; b < BoneCount; ++b) {
        const float m = m_rig.boneMass(b);
        sum += velocity(b) * m;
        mass += m;
    }
    return sum / mass;
}

void HumanoidRagdoll::sever(int bone)
{
    if (bone <= 0 || bone >= BoneCount)
        return;
    m_severed |= 1u << bone;
    if (!m_ragdoll)
        return;
    const int ci = m_rig.ragdollSettings()->GetConstraintIndexForBodyIndex(bone);
    if (ci >= 0 && ci < int(m_ragdoll->GetConstraintCount()))
        m_ragdoll->GetConstraint(ci)->SetEnabled(false);
}

void HumanoidRagdoll::goLimp()
{
    if (!m_ragdoll || !m_motorsOn)
        return;
    for (int i = 0; i < int(m_ragdoll->GetConstraintCount()); ++i) {
        JPH::TwoBodyConstraint* c = m_ragdoll->GetConstraint(i);
        if (c->GetSubType() == JPH::EConstraintSubType::SwingTwist) {
            auto* st = static_cast<JPH::SwingTwistConstraint*>(c);
            st->SetSwingMotorState(JPH::EMotorState::Off);
            st->SetTwistMotorState(JPH::EMotorState::Off);
        } else if (c->GetSubType() == JPH::EConstraintSubType::Hinge) {
            static_cast<JPH::HingeConstraint*>(c)->SetMotorState(JPH::EMotorState::Off);
        }
    }
    m_motorsOn = false;
}

void HumanoidRagdoll::addImpulse(int bone, const glm::vec3& impulse)
{
    if (m_ragdoll)
        m_world.bodies().AddImpulse(m_ragdoll->GetBodyID(bone), toJolt(impulse));
}

glm::vec3 HumanoidRagdoll::velocity(int bone) const
{
    return m_ragdoll ? toGlm(m_world.bodies().GetLinearVelocity(m_ragdoll->GetBodyID(bone))) : glm::vec3(0.0f);
}

float HumanoidRagdoll::speed() const
{
    float best = 0.0f;
    if (m_ragdoll)
        for (int b = 0; b < BoneCount; ++b)
            best = std::max(best, glm::length(velocity(b)));
    return best;
}

glm::vec3 HumanoidRagdoll::pelvisPosition() const
{
    return m_ragdoll ? toGlm(m_world.bodies().GetPosition(m_ragdoll->GetBodyID(Pelvis))) : glm::vec3(0.0f);
}

bool HumanoidRagdoll::asleep() const { return !m_ragdoll || !m_ragdoll->IsActive(); }

JPH::BodyID HumanoidRagdoll::body(int bone) const
{
    if (!m_active || !m_ragdoll || bone < 0 || bone >= int(m_ragdoll->GetBodyCount()))
        return JPH::BodyID();
    return m_ragdoll->GetBodyID(bone);
}

int HumanoidRagdoll::boneOf(const JPH::BodyID& id) const
{
    if (!m_active || !m_ragdoll)
        return -1;
    for (int b = 0; b < int(m_ragdoll->GetBodyCount()); ++b)
        if (m_ragdoll->GetBodyID(b) == id)
            return b;
    return -1;
}

} // namespace redline::physics
