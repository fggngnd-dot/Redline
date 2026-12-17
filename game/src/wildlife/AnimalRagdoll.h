#pragma once
// A shot or run-over animal goes limp: a Jolt ragdoll built from its
// skeleton (body, neck, head, tail, and three parts per leg), so it drops,
// tumbles down a slope or folds over a car's bonnet like a real carcass.

#include "AnimalBody.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Ragdoll/Ragdoll.h>

#include <memory>

namespace sandbox::wildlife {

// Ragdoll settings for one build of animal (shared by every animal of that build).
class AnimalRagdollSettings {
public:
    explicit AnimalRagdollSettings(const AnimalSkeleton& skeleton);
    const JPH::RagdollSettings* settings() const { return m_ragdoll.GetPtr(); }

private:
    JPH::Ref<JPH::Skeleton> m_skeleton;
    JPH::Ref<JPH::RagdollSettings> m_ragdoll;
};

class AnimalRagdoll {
public:
    AnimalRagdoll(redline::physics::PhysicsWorld& world, const AnimalRagdollSettings& settings);
    ~AnimalRagdoll();
    AnimalRagdoll(const AnimalRagdoll&) = delete;
    AnimalRagdoll& operator=(const AnimalRagdoll&) = delete;

    void activate(const AnimalBones& bones, const glm::vec3& velocity);
    void read(AnimalBones& out) const;
    void addImpulse(int bone, const glm::vec3& impulse, const glm::vec3& point);
    float speed() const;
    bool asleep() const;
    int boneOf(const JPH::BodyID& id) const;

private:
    redline::physics::PhysicsWorld& m_world;
    const AnimalRagdollSettings& m_settings;
    JPH::Ref<JPH::Ragdoll> m_ragdoll;
};

} // namespace sandbox::wildlife
