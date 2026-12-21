#pragma once
// A human body for physics: a skeleton of 14 bones at real-world size, the
// joint limits of a real body, and the ragdoll built from them.
//
// Conventions (model space): metres, Y up, the character faces +Z, its
// left is +X, and its feet stand on Y = 0. In the rest pose ("standing to
// attention", arms at the sides) every bone's rotation is the identity, so
// a pose is just a rotation per bone relative to its parent.

#include "redline/physics/PhysicsWorld.h"

#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>

#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace redline::physics {

enum Bone : int {
    Pelvis, Spine, Chest, Head,
    UpperArmL, ForeArmL, UpperArmR, ForeArmR,
    ThighL, ShinL, FootL, ThighR, ShinR, FootR,
    BoneCount
};

// A bone's placement in the world (or in model space).
struct BoneTransform {
    glm::vec3 position{0.0f}; // the joint at the top of the bone
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};

// A pose: each bone's rotation relative to its parent's, plus how far the
// pelvis is moved from where it stands at rest (crouching, bobbing...).
struct HumanoidPose {
    std::array<glm::quat, BoneCount> local;
    glm::vec3 pelvisOffset{0.0f};
    HumanoidPose() { local.fill(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); }
};

struct HumanoidBoneInfo {
    const char* name;
    int parent;              // -1 for the pelvis
    glm::vec3 offset;        // rest position relative to the parent's joint (for a 1.78 m person)
    glm::vec3 boneDirection; // which way the bone extends from its joint at rest
    float length;            // joint to the end of the bone (metres)
    float radius;            // thickness for collision
    float mass;              // kg, for a 75 kg person
};

const HumanoidBoneInfo& humanoidBone(int bone);

// One slice through the torso at rest (for keeping arms out of bellies): how
// wide and deep the body is at `height` above a torso bone's joint, in that
// bone's frame (x out to the sides, z forward from the joint).
struct TorsoSection {
    int bone = 0;         // Pelvis, Spine or Chest
    float height = 0.0f;  // above that bone's joint (metres)
    float halfWidth = 0.0f, front = 0.0f, back = 0.0f;
};

// One person's own build (runtime retargeting, as GTA 6 adapts its motion to
// each body): every bone's rest offset and length, how thick each part is, and
// the torso's slices. Measured off that person's skin (sandbox::measureHumanBody)
// so the skeleton and the skin agree for every body, not just the average one.
struct BodyProportions {
    bool valid = false;
    std::array<glm::vec3, BoneCount> offset{}; // rest offset from the parent's joint (the pelvis: from the feet)
    std::array<float, BoneCount> length{};      // joint to the end of the bone
    std::array<float, BoneCount> girth{};       // thickness against the reference body at the same height (1 = same)
    std::array<TorsoSection, 4> torso{};        // hips, waist, belly, chest
    float thighSpread = 0.0f;                   // radians the thighs stand apart at rest, so heavy thighs don't meet
};

// The size of one person and their ragdoll. Make one per body type; many
// characters can share it.
class HumanoidRig {
public:
    explicit HumanoidRig(float heightMetres = 1.78f, float massKg = 75.0f, const BodyProportions* body = nullptr);

    float height() const { return m_height; }
    float scale() const { return m_scale; } // relative to the 1.78 m reference
    float mass() const { return m_mass; }
    // Rest-pose joint position in model space (feet on the ground at the origin).
    glm::vec3 restJoint(int bone) const { return m_restJoints[size_t(bone)]; }
    glm::vec3 restOffset(int bone) const { return m_offsets[size_t(bone)]; }
    float boneLength(int bone) const { return m_lengths[size_t(bone)]; }
    // How thick a part is against the average body at this height (1 = same).
    float girth(int bone) const { return m_girth[size_t(bone)]; }
    float boneRadius(int bone) const { return humanoidBone(bone).radius * m_scale * m_girth[size_t(bone)]; }
    // Hip joint to ankle, and that against the average body at this height (long legs > 1).
    float legLength() const { return m_legLength; }
    float legScale() const { return m_legLength / (kReferenceLeg * m_scale); }
    // The torso's slices, for keeping arms clear of it (TorsoSection).
    const std::array<TorsoSection, 4>& torso() const { return m_torso; }
    float thighSpread() const { return m_thighSpread; }
    bool measured() const { return m_measured; }
    static constexpr float kReferenceLeg = 0.881f; // the reference body's hip-to-ankle, for 1.78 m
    // This person's mass of one body part (kg).
    float boneMass(int bone) const;

    // Places every bone in the world for a pose, standing at `feet` and turned by `facing`.
    void poseToWorld(const HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing,
                     std::array<BoneTransform, BoneCount>& out) const;
    // The reverse: local rotations from world bone transforms (e.g. a ragdoll's).
    void worldToPose(const std::array<BoneTransform, BoneCount>& world, HumanoidPose& out) const;

    const JPH::Skeleton* skeleton() const { return m_skeleton.GetPtr(); }
    const JPH::RagdollSettings* ragdollSettings() const { return m_ragdoll.GetPtr(); }

private:
    float m_height, m_scale, m_mass;
    std::array<glm::vec3, BoneCount> m_restJoints{};
    std::array<glm::vec3, BoneCount> m_offsets{};
    std::array<float, BoneCount> m_lengths{}, m_girth{};
    std::array<TorsoSection, 4> m_torso{};
    float m_legLength = 0.0f, m_thighSpread = 0.0f;
    bool m_measured = false;
    JPH::Ref<JPH::Skeleton> m_skeleton;
    JPH::Ref<JPH::RagdollSettings> m_ragdoll;
};

// One person's ragdoll in a physics world.
class HumanoidRagdoll {
public:
    HumanoidRagdoll(PhysicsWorld& world, const HumanoidRig& rig);
    ~HumanoidRagdoll();
    HumanoidRagdoll(const HumanoidRagdoll&) = delete;
    HumanoidRagdoll& operator=(const HumanoidRagdoll&) = delete;

    // Puts the ragdoll into the world in this pose, moving at this velocity.
    void activate(const std::array<BoneTransform, BoneCount>& world, const glm::vec3& velocity);
    // Takes it out of the world again.
    void deactivate();
    bool active() const { return m_active; }

    void read(std::array<BoneTransform, BoneCount>& out) const;
    // Muscles: drive the joints toward a pose with the given strength
    // (0 = completely limp, 1 = a strong person bracing). Call every step.
    void driveToward(const HumanoidPose& pose, float strength);
    // Finer muscles (active ragdolls): per joint, the most torque the muscle
    // can make (N·m; the joint between a bone and its parent) and how stiff
    // it is (spring frequency, Hz: ~4 soft .. ~20 rigid).
    void drive(const HumanoidPose& pose, const std::array<float, BoneCount>& torque,
               const std::array<float, BoneCount>& frequency);
    void goLimp();

    // Pushes on one part: a force for this step (N), a torque (N·m), an
    // impulse at a point (kg·m/s).
    void addForce(int bone, const glm::vec3& force);
    void addTorque(int bone, const glm::vec3& torque);
    void addImpulseAt(int bone, const glm::vec3& impulse, const glm::vec3& point);
    glm::vec3 angularVelocity(int bone) const;
    // One part's placement in the world (its joint and rotation).
    BoneTransform boneTransform(int bone) const;
    // The whole body's centre of mass and how fast it moves.
    glm::vec3 centerOfMass() const;
    glm::vec3 centerOfMassVelocity() const;
    const HumanoidRig& rig() const { return m_rig; }
    // Cuts a bone (and everything below it) loose from its parent: the joint
    // holding it on stops working, so the piece falls away on its own.
    void sever(int bone);
    bool severed(int bone) const { return bone >= 0 && bone < BoneCount && ((m_severed >> bone) & 1u); }

    void addImpulse(int bone, const glm::vec3& impulse);
    glm::vec3 velocity(int bone) const;
    float speed() const; // fastest-moving part, m/s
    glm::vec3 pelvisPosition() const;
    bool asleep() const;
    // The physics body of one bone (invalid while not active), and the bone
    // a body belongs to (-1 if it isn't one of this ragdoll's).
    JPH::BodyID body(int bone) const;
    int boneOf(const JPH::BodyID& id) const;

private:
    PhysicsWorld& m_world;
    const HumanoidRig& m_rig;
    JPH::Ref<JPH::Ragdoll> m_ragdoll;
    bool m_active = false;
    bool m_motorsOn = false;
    uint32_t m_severed = 0;
};

} // namespace redline::physics
