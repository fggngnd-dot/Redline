// Headless checks for the physics layer: no window, no graphics card.
// Run RedlinePhysicsChecks; it prints each check and returns non-zero if
// any failed. Handy after changing joint limits, the character
// controller, or Jolt versions.

#include <redline/physics/CharacterController.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

using namespace redline::physics;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failures;
}

// Signed bend of a hinge-like joint about the parent's X axis.
float bendAboutX(const glm::quat& local)
{
    const glm::vec3 down = local * glm::vec3(0, -1, 0);
    return std::atan2(-down.z, -down.y); // + when the bone swings back
}

void addFloor(PhysicsWorld& w)
{
    JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
    w.addStatic(floor.GetPtr(), {0, -1, 0});
    JPH::RefConst<JPH::Shape> kerb = new JPH::BoxShape(JPH::Vec3(10, 0.09f, 10));
    w.addStatic(kerb.GetPtr(), {0, 0.09f, 15}); // an 18 cm kerb starting at z = 5
}

} // namespace

int main()
{
    PhysicsWorld world;
    addFloor(world);
    HumanoidRig rig;

    // 1) Joint limits point the right way: a bent knee and elbow stay bent
    //    (if a limit were mirrored, the joint would snap straight or the wrong way).
    {
        HumanoidRagdoll ragdoll(world, rig);
        HumanoidPose pose;
        pose.local[ShinL] = glm::angleAxis(1.0f, glm::vec3(1, 0, 0));      // knee bent 57°
        pose.local[ForeArmL] = glm::angleAxis(-1.0f, glm::vec3(1, 0, 0));  // elbow bent 57°
        std::array<BoneTransform, BoneCount> bones;
        rig.poseToWorld(pose, {0, 0.6f, 0}, glm::quat(1, 0, 0, 0), bones);
        ragdoll.activate(bones, glm::vec3(0.0f));
        world.step(1.0f / 60.0f);
        ragdoll.read(bones);
        HumanoidPose after;
        rig.worldToPose(bones, after);
        check(std::abs(bendAboutX(after.local[ShinL]) - 1.0f) < 0.15f, "knee bends backward within its limits",
              bendAboutX(after.local[ShinL]));
        check(std::abs(bendAboutX(after.local[ForeArmL]) + 1.0f) < 0.15f, "elbow bends forward within its limits",
              bendAboutX(after.local[ForeArmL]));

        // 2) Dropped from standing, it collapses and comes to rest without exploding.
        float worst = 0.0f;
        for (int i = 0; i < 60 * 6; ++i) {
            world.step(1.0f / 60.0f);
            worst = std::max(worst, ragdoll.speed());
        }
        ragdoll.read(bones);
        check(worst < 12.0f, "ragdoll never moves absurdly fast while collapsing (m/s)", worst);
        check(ragdoll.speed() < 0.3f, "ragdoll comes to rest within 6 s (m/s)", ragdoll.speed());
        check(bones[Pelvis].position.y > 0.03f && bones[Pelvis].position.y < 0.45f, "ragdoll lies on the floor (pelvis height m)",
              bones[Pelvis].position.y);
        bool stretched = false;
        for (int b = 1; b < BoneCount; ++b) {
            const int p = humanoidBone(b).parent;
            const glm::vec3 expect = bones[size_t(p)].rotation * rig.restOffset(b);
            if (glm::length(bones[size_t(b)].position - (bones[size_t(p)].position + expect)) > 0.03f)
                stretched = true;
        }
        check(!stretched, "joints stay together (no limb pulled out of its socket)", 0.0);
    }

    // 3) A ragdoll whose muscles brace as hard as they can still falls over
    //    (muscles must never be strong enough to stand a knocked-out body up).
    {
        HumanoidRagdoll ragdoll(world, rig);
        std::array<BoneTransform, BoneCount> bones;
        rig.poseToWorld(HumanoidPose{}, {20, 0.02f, 0}, glm::quat(1, 0, 0, 0), bones);
        ragdoll.activate(bones, glm::vec3(0.3f, 0.0f, 0.0f));
        HumanoidPose brace;
        brace.local[UpperArmL] = glm::angleAxis(-1.3f, glm::vec3(1, 0, 0));
        brace.local[UpperArmR] = glm::angleAxis(-1.3f, glm::vec3(1, 0, 0));
        for (int i = 0; i < 48; ++i) {
            ragdoll.driveToward(brace, 1.0f);
            world.step(1.0f / 60.0f);
        }
        ragdoll.read(bones);
        // A body that crumples drops its hips fast; one stiff as a plank would still be near 1 m.
        check(bones[Pelvis].position.y < 0.5f, "a bracing ragdoll's legs buckle (pelvis height after 0.8 s, m)",
              bones[Pelvis].position.y);
    }

    // 4) The walking character: stands on the floor, walks up an 18 cm kerb.
    {
        CharacterController c(world, CharacterSettings{}, {0, 0.05f, 0});
        for (int i = 0; i < 30; ++i)
            c.update(1.0f / 60.0f, {0, -9.81f / 60.0f, 0});
        check(c.onGround(), "character stands on the ground", c.position().y);
        for (int i = 0; i < 60 * 3; ++i) {
            glm::vec3 v(0.0f, c.onGround() ? 0.0f : c.velocity().y - 9.81f / 60.0f, 3.6f);
            c.update(1.0f / 60.0f, v);
        }
        check(c.position().z > 9.0f, "character jogs forward (z m)", c.position().z);
        check(std::abs(c.position().y - 0.18f) < 0.06f, "character stepped up onto the kerb (feet height m)", c.position().y);
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll physics checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
