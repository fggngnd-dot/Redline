#pragma once
// Range dummies: life-size people to practise on (stand-ins until the
// streets have pedestrians). They stand around, flinch and stagger when
// hit, go down as ragdolls when they've had enough (shot in the head,
// knocked flat by a bat) and get back up if they still can.
//
// Anything a bullet can hit that isn't a plain physics body goes through
// HitTarget, so pedestrians can plug into the same shooting code later.

#include "../Animation.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <memory>
#include <vector>

namespace sandbox::combat {

// Something shootable that isn't a physics body right now (a person
// standing, walking...).
struct HitResult {
    float distance = 0.0f;
    int bone = -1;
    glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
};

// Ray against a person's body, bone by bone (capsules, a rounder head).
// `bones`: world transforms; `scale`: the rig's. Nearest hit under maxDistance.
bool raycastBones(const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones, float scale,
                  const glm::vec3& from, const glm::vec3& dir, float maxDistance, HitResult& hit);

class TargetDummies {
public:
    struct Dummy {
        enum class State { Standing, Ragdoll, GettingUp, Dead };
        State state = State::Standing;
        int look = 0;            // which outfit
        glm::vec3 feet{0.0f};
        float yaw = 0.0f;        // faces (sin yaw, 0, cos yaw)
        float health = 100.0f;
        float time = 0.0f;
        float stateTime = 0.0f;
        float flinch = 0.0f;     // 1 just hit, fading
        glm::vec3 flinchDir{0.0f}; // which way the hit pushed (model space)
        int flinchBone = -1;
        float stillTime = 0.0f;
        std::unique_ptr<redline::physics::HumanoidRagdoll> ragdoll;
        std::array<redline::physics::BoneTransform, redline::physics::BoneCount> bones{}, previous{};
        redline::physics::HumanoidPose getUpFrom;
        glm::vec3 getUpPelvisFrom{0.0f};
        uint32_t id = 0;
    };

    TargetDummies(redline::physics::PhysicsWorld& physics, const redline::physics::HumanoidRig& rig);
    ~TargetDummies();

    // A row of dummies `distance` metres ahead of `from`, facing back.
    void spawnRow(const glm::vec3& from, float yaw, float distance, int count);
    void spawn(const glm::vec3& feet, float yaw);
    void clear();

    void beforePhysics(float dt);
    void afterPhysics(const glm::vec3& playerFeet);

    // Ray against the standing ones (ragdolls are physics bodies: use findBody).
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, size_t& which, HitResult& hit) const;
    // The dummy and bone a ragdoll body belongs to.
    bool findBody(const JPH::BodyID& body, size_t& which, int& bone) const;

    // A hit: damage (a person has 100), the push (N·s) and where.
    // Returns true if it put them down.
    bool hit(size_t which, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee);

    const std::vector<std::unique_ptr<Dummy>>& dummies() const { return m_dummies; }
    static constexpr size_t kMax = 32; // (the dev menu's body pile-up stacks this many)

private:
    void knockDown(Dummy& d, int bone, const glm::vec3& impulse);
    void pose(Dummy& d);

    redline::physics::PhysicsWorld& m_physics;
    const redline::physics::HumanoidRig& m_rig;
    std::vector<std::unique_ptr<Dummy>> m_dummies;
    uint32_t m_nextId = 1;
};

} // namespace sandbox::combat
