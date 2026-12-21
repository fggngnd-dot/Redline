// Motion capture and active ragdolls, headless: the clips load and loop,
// locomotion blends by speed, and an active ragdoll standing on a flat floor
// shrugs off a nudge, staggers and steps after a shove, goes down from a
// hard hit, braces, lies there and can get up, and buckles when killed.
//
// RedlineMotionChecks [--dump folder]: --dump writes each scenario's bones
// (30 fps CSV) for tools/mocap/plot_ragdoll.py.

#include "Animation.h"
#include "motion/ActiveRagdoll.h"
#include "motion/Chill.h"
#include "motion/GetUp.h"
#include "motion/Activities.h"
#include "motion/Motion.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <glm/geometric.hpp>
#include <string>

using namespace redline::physics;
using sandbox::motion::ActiveRagdoll;
using sandbox::motion::Hit;

namespace {

int g_failures = 0;
std::string g_dump;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failures;
}

struct Outcome {
    float minPelvis = 10.0f, endPelvis = 0.0f, travelled = 0.0f;
    int steps = 0, grabs = 0;
    bool fell = false, recovered = false, readyToGetUp = false, dead = false;
    float recoveredAt = -1.0f;
};

// Stands a ragdoll up in an idle pose, runs `seconds`, calling `at(t)` each step.
// A waist-high railing (1 m, 5 cm thick) running along z this far off to his left (+x); 0 = none.
float g_railAt = 0.0f;

Outcome run(const char* name, float seconds, const std::function<void(float, ActiveRagdoll&)>& at)
{
    PhysicsWorld world;
    JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(200, 1, 200));
    world.addStatic(floor.GetPtr(), {0, -1, 0});
    JPH::RefConst<JPH::Shape> rail = new JPH::BoxShape(JPH::Vec3(0.025f, 0.5f, 3.0f));
    if (g_railAt > 0.0f)
        world.addStatic(rail.GetPtr(), {g_railAt, 0.5f, 0.0f});
    HumanoidRig rig;
    HumanoidRagdoll ragdoll(world, rig);
    HumanoidPose stance;
    sandbox::motion::idle(0.0f, 1, stance);
    std::array<BoneTransform, BoneCount> bones;
    rig.poseToWorld(stance, {0, 0.0f, 0}, glm::quat(1, 0, 0, 0), bones);
    ragdoll.activate(bones, glm::vec3(0.0f));
    ActiveRagdoll ar(ragdoll);
    ar.start(0.0f, stance, 7);

    FILE* f = nullptr;
    if (!g_dump.empty()) {
        f = std::fopen((g_dump + "/" + name + ".csv").c_str(), "w");
    }
    Outcome o;
    const float dt = 1.0f / 60.0f;
    const glm::vec3 start = ragdoll.pelvisPosition();
    int frame = 0;
    for (float t = 0.0f; t < seconds; t += dt, ++frame) {
        at(t, ar);
        ar.step(world, dt);
        world.step(dt);
        const glm::vec3 p = ragdoll.pelvisPosition();
        o.minPelvis = std::min(o.minPelvis, p.y);
        if (ar.mode() == ActiveRagdoll::Mode::Falling || ar.mode() == ActiveRagdoll::Mode::Down)
            o.fell = true;
        if (ar.recovered() && !o.recovered && t > 0.5f) {
            o.recovered = true;
            o.recoveredAt = t;
        }
        if (ar.readyToGetUp())
            o.readyToGetUp = true;
        if (f && frame % 2 == 0) {
            ragdoll.read(bones);
            std::fprintf(f, "%.3f,%s", t, ar.modeName());
            for (const BoneTransform& b : bones)
                std::fprintf(f, ",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f", b.position.x, b.position.y, b.position.z,
                             b.rotation.w, b.rotation.x, b.rotation.y, b.rotation.z);
            std::fprintf(f, "\n");
        }
    }
    if (f)
        std::fclose(f);
    if (std::getenv("MOTION_DEBUG")) {
        ragdoll.read(bones);
        HumanoidPose now;
        rig.worldToPose(bones, now);
        for (int b = 0; b < BoneCount; ++b) {
            const glm::quat d = glm::inverse(stance.local[size_t(b)]) * now.local[size_t(b)];
            const glm::vec3 up = bones[size_t(b)].rotation * glm::vec3(0, 1, 0);
            std::printf("    %-11s off-stance %5.1f deg  world up (%.2f %.2f %.2f)\n", humanoidBone(b).name,
                        double(glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(d.w))))), up.x, up.y, up.z);
        }
    }
    o.endPelvis = ragdoll.pelvisPosition().y;
    o.travelled = glm::length(glm::vec2(ragdoll.pelvisPosition().x - start.x, ragdoll.pelvisPosition().z - start.z));
    o.steps = ar.steps();
    o.grabs = ar.grabs();
    o.dead = ar.mode() == ActiveRagdoll::Mode::Dead;
    std::printf("  %-14s end mode %-10s pelvis min %.2f end %.2f, %d steps, moved %.2f m, recovered %s\n", name,
                ar.modeName(), o.minPelvis, o.endPelvis, o.steps, o.travelled,
                o.recovered ? std::to_string(o.recoveredAt).c_str() : "no");
    return o;
}

Hit push(glm::vec3 impulse, int bone = Chest, Hit::Kind kind = Hit::Kind::Push)
{
    Hit i;
    i.kind = kind;
    i.bone = bone;
    i.impulse = impulse;
    return i;
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--dump") == 0)
            g_dump = argv[i + 1];

    // --- The clips ---
    check(sandbox::motion::available(), "motion capture clips load", double(sandbox::motion::library().clips().size()));
    for (const char* name : {"walk", "jog", "run", "sprint", "idle", "getup_back", "getup_front", "walk_hurt_leg"})
        check(sandbox::motion::clip(name) != nullptr, name, 0.0);
    if (const auto* walk = sandbox::motion::clip("walk")) {
        check(walk->cycle && walk->loops, "walk is a cycle", walk->duration());
        check(walk->speed > 1.0f && walk->speed < 1.7f, "walk pace is a person's (m/s)", walk->speed);
        // The loop's seam: the last frame flows into the first.
        HumanoidPose a, b;
        walk->sample(walk->duration() - 0.001f, a);
        walk->sample(0.0f, b);
        float worst = 0.0f;
        for (int k = 1; k < BoneCount; ++k)
            worst = std::max(worst, 1.0f - std::abs(glm::dot(a.local[size_t(k)], b.local[size_t(k)])));
        check(worst < 0.02f, "walk loops without a jump", worst);
    }
    {
        // Every idle stands upright (the active ragdoll balances on it as its stance).
        HumanoidRig rig;
        float worst = 0.0f;
        for (uint32_t seed = 0; seed < 24; ++seed)
            for (float t : {0.0f, 2.0f, 5.0f}) {
                HumanoidPose pose;
                sandbox::motion::idle(t, seed, pose);
                std::array<BoneTransform, BoneCount> bones;
                rig.poseToWorld(pose, {0, 0, 0}, glm::quat(1, 0, 0, 0), bones);
                const glm::vec3 up = bones[Chest].rotation * glm::vec3(0, 1, 0);
                const float tilt = glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)));
                if (tilt > worst)
                    std::printf("    idle seed %u t %.0f: chest tilt %.0f deg\n", seed, double(t), double(tilt));
                worst = std::max(worst, tilt);
            }
        check(worst < 20.0f, "idles stand upright (worst chest tilt, degrees)", worst);
        if (std::getenv("MOTION_DEBUG"))
            for (const char* name : {"idle", "idle_b", "idle_still", "idle_wait", "idle_wait_b", "idle_shift", "idle_bus", "talk"})
                if (const auto* c = sandbox::motion::clip(name)) {
                    std::printf("    %-16s", name);
                    for (float t = 0.0f; t < c->duration(); t += 1.0f) {
                        HumanoidPose pose;
                        c->sample(t, pose);
                        std::array<BoneTransform, BoneCount> bones;
                        rig.poseToWorld(pose, {0, 0, 0}, glm::quat(1, 0, 0, 0), bones);
                        const glm::vec3 up = bones[Chest].rotation * glm::vec3(0, 1, 0);
                        std::printf(" %2.0f", double(glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)))));
                    }
                    std::printf("\n");
                }
    }
    if (const auto* sprint = sandbox::motion::clip("sprint"))
        check(sprint->speed > 5.0f, "sprint is fast (m/s)", sprint->speed);
    {
        // Strides grow with speed; poses blend without blowing up.
        const float s1 = sandbox::motion::strideLength(sandbox::motion::Gait::Normal, 1.4f, 0);
        const float s2 = sandbox::motion::strideLength(sandbox::motion::Gait::Normal, 3.5f, 0);
        const float s3 = sandbox::motion::strideLength(sandbox::motion::Gait::Normal, 6.5f, 0);
        check(s1 < s2 && s2 < s3, "strides lengthen with speed (m at 6.5 m/s)", s3);
        HumanoidPose p;
        sandbox::LocomotionState s;
        s.speed = 2.4f;
        s.phase = 1.0f;
        p = sandbox::locomotionPose(s);
        float len = 0.0f;
        for (const glm::quat& q : p.local)
            len += std::abs(glm::length(q) - 1.0f);
        check(len < 1e-3f, "blended pose is valid", len);
    }

    // --- Active ragdolls ---
    const Outcome still = run("stand", 4.0f, [](float, ActiveRagdoll&) {});
    check(!still.fell && still.endPelvis > 0.8f, "stands on its own (pelvis m)", still.endPelvis);

    const Outcome nudge = run("nudge", 4.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f)
            ar.hit(push({0, 0, 60.0f}));
    });
    check(!nudge.fell, "a nudge doesn't knock them over (pelvis m)", nudge.minPelvis);
    check(nudge.recovered, "steady again after a nudge (s)", nudge.recoveredAt);

    const Outcome shove = run("shove", 5.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f)
            ar.hit(push({0, 0, 120.0f}));
    });
    check(!shove.fell && shove.steps >= 1, "a shove: staggers, steps, stays up (steps)", shove.steps);

    const Outcome side = run("shove_side", 5.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f)
            ar.hit(push({110.0f, 0, 0}));
    });
    check(!side.fell && side.steps >= 1, "a shove from the side: steps sideways (steps)", side.steps);

    const Outcome back = run("shove_back", 5.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f)
            ar.hit(push({0, 0, -110.0f}));
    });
    check(!back.fell && back.steps >= 1, "a shove from the front: steps back (steps)", back.steps);

    const Outcome flatten = run("knockdown", 8.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f)
            ar.hit(push({0, 30.0f, 300.0f}));
    });
    check(flatten.fell && flatten.minPelvis < 0.4f, "a hard hit puts them down (pelvis m)", flatten.minPelvis);
    check(flatten.readyToGetUp, "down, then ready to get up", 0.0);

    // Euphoria-style: a hard shove toward a railing; he grabs it and stays up (without it, he goes down).
    {
        auto shoveLeft = [](float t, ActiveRagdoll& ar) {
            if (std::abs(t - 0.5f) < 0.008f)
                ar.hit(push({240.0f, 20.0f, 0.0f}));
        };
        const Outcome open = run("shove_open", 5.0f, shoveLeft);
        g_railAt = 0.75f;
        const Outcome railed = run("shove_rail", 5.0f, shoveLeft);
        g_railAt = 0.0f;
        check(open.fell && open.grabs == 0, "a hard shove with nothing to hold puts him down", open.minPelvis);
        check(railed.grabs >= 1, "with a railing there, a hand goes out and grabs it (grabs)", railed.grabs);
        check(railed.recovered && railed.minPelvis > open.minPelvis + 0.3f, "and catches himself on it, back on his feet (lowest pelvis m)", railed.minPelvis);
    }

    const Outcome shot = run("shot_leg", 5.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f) {
            Hit i = push({0, 0, 25.0f}, ThighR, Hit::Kind::Bullet);
            i.severity = 0.3f;
            ar.hit(i);
        }
    });
    check(shot.steps >= 1, "shot in the leg: staggers (steps)", shot.steps);

    const Outcome badly = run("shot_badly", 6.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f) {
            Hit i = push({0, 0, 20.0f}, Spine, Hit::Kind::Bullet);
            i.severity = 0.8f;
            i.collapse = true;
            ar.hit(i);
        }
    });
    check(badly.fell && !badly.dead && badly.steps >= 1, "badly hurt: staggers, then sinks down alive (steps)", badly.steps);

    const Outcome killed = run("killed", 5.0f, [](float t, ActiveRagdoll& ar) {
        if (std::abs(t - 0.5f) < 0.008f) {
            Hit i = push({0, 0, 20.0f}, Chest, Hit::Kind::Bullet);
            i.severity = 1.0f;
            i.fatal = true;
            ar.hit(i);
        }
    });
    check(killed.fell && killed.dead, "a fatal shot: knees buckle, down for good", killed.minPelvis);

    // Playtest 2: people walking and running with their heads tipped back at the sky.
    // Every walk and run clip, through the neck limit: the head no more than ~8 degrees
    // chin-up against the hips (spine + chest + neck added up).
    {
        auto backOf = [](const glm::quat& r) {
            const glm::vec3 f = r * glm::vec3(0.0f, 0.0f, 1.0f);
            return std::atan2(f.y, std::max(f.z, 1e-3f));
        };
        float worst = -1.0f, worstRaw = -1.0f;
        int sampled = 0;
        for (int g = 0; g < int(sandbox::motion::Gait::Count); ++g)
            for (float speed : {1.4f, 4.0f})
                for (int i = 0; i < 16; ++i) {
                    redline::physics::HumanoidPose pose;
                    if (!sandbox::motion::locomotion(sandbox::motion::Gait(g), speed, float(i) / 16.0f, float(i) * 0.1f, 7u, pose))
                        continue;
                    ++sampled;
                    auto net = [&] { return backOf(pose.local[Head]) + backOf(pose.local[Chest]) + backOf(pose.local[Spine]); };
                    worstRaw = std::max(worstRaw, net());
                    sandbox::motion::limitNeck(pose);
                    worst = std::max(worst, net());
                }
        if (sampled > 0) {
            std::printf("  (walk/run clips: head up to %.0f deg back before the neck limit)\n", double(worstRaw) * 57.3);
            check(worst < 0.16f, "walking and running, nobody stares at the sky (deg)", double(worst) * 57.3);
        }
    }

    // --- Chilling: left alone, he settles into a pose that fits the spot ---
    {
        std::printf("Chilling\n");
        using sandbox::motion::Chill;
        HumanoidRig rig;
        const glm::quat face(1, 0, 0, 0);
        auto wrist = [&](const std::array<BoneTransform, BoneCount>& w, int fore) {
            return w[size_t(fore)].position + w[size_t(fore)].rotation * glm::vec3(0.0f, -(rig.boneLength(fore) - 0.18f), 0.0f);
        };
        // A wall 0.6 m behind him.
        {
            PhysicsWorld world;
            JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(50, 1, 50));
            world.addStatic(floor.GetPtr(), {0, -1, 0});
            JPH::RefConst<JPH::Shape> wallShape = new JPH::BoxShape(JPH::Vec3(3.0f, 1.5f, 0.1f));
            world.addStatic(wallShape.GetPtr(), {0, 1.5f, -0.7f});
            world.optimizeBroadPhase();
            const auto spot = sandbox::motion::findChillSpot(world, glm::vec3(0.0f), 0.0f, rig, true, 1u);
            check(spot.pose == Chill::LeanWall, "a wall behind him: he leans back on it (pose)", double(int(spot.pose)));
            check(std::abs(spot.yaw) < 0.2f && std::abs(spot.feet.z + 0.3f) < 0.05f, "his back to it, heels 0.3 m out (z)", spot.feet.z);
            const glm::quat facing = glm::angleAxis(spot.yaw, glm::vec3(0, 1, 0));
            const HumanoidPose p = sandbox::motion::chillPose(spot, 30.0f, 3u, rig, spot.feet, facing);
            std::array<BoneTransform, BoneCount> w;
            rig.poseToWorld(p, spot.feet, facing, w);
            const float back = w[Chest].position.z + (-0.6f); // the wall's face is at z = -0.6
            const float shoulders = std::min(w[UpperArmL].position.z, w[UpperArmR].position.z) - (-0.6f);
            check(shoulders > 0.05f && shoulders < 0.22f, "his shoulders rest just off the wall (m)", shoulders);
            (void)back;
            const glm::vec3 l = wrist(w, ForeArmL), r = wrist(w, ForeArmR);
            check(l.x < w[Chest].position.x && r.x > w[Chest].position.x && l.z > w[Chest].position.z + 0.08f,
                  "arms folded: each hand over the other side of his chest (left hand x)", l.x);
        }
        // A waist-high railing in front.
        {
            PhysicsWorld world;
            JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(50, 1, 50));
            world.addStatic(floor.GetPtr(), {0, -1, 0});
            JPH::RefConst<JPH::Shape> railShape = new JPH::BoxShape(JPH::Vec3(3.0f, 0.5f, 0.03f));
            world.addStatic(railShape.GetPtr(), {0, 0.5f, 0.7f});
            world.optimizeBroadPhase();
            const auto spot = sandbox::motion::findChillSpot(world, glm::vec3(0.0f), 0.0f, rig, true, 1u);
            check(spot.pose == Chill::LeanRail && std::abs(spot.railHeight - 1.0f) < 0.05f, "a railing in front: forearms on it (rail height)",
                  spot.railHeight);
            const glm::quat facing = glm::angleAxis(spot.yaw, glm::vec3(0, 1, 0));
            const HumanoidPose p = sandbox::motion::chillPose(spot, 12.0f, 1u, rig, spot.feet, facing);
            std::array<BoneTransform, BoneCount> w;
            rig.poseToWorld(p, spot.feet, facing, w);
            const float lh = wrist(w, ForeArmL).y, rh = wrist(w, ForeArmR).y;
            check(std::abs(lh - 1.05f) < 0.06f && std::abs(rh - 1.05f) < 0.06f, "both wrists rest on the rail (m)", lh);
        }
        // Open ground: stands easy, arms folded, only breathing and slow weight shifts.
        {
            PhysicsWorld world;
            JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(50, 1, 50));
            world.addStatic(floor.GetPtr(), {0, -1, 0});
            world.optimizeBroadPhase();
            const auto spot = sandbox::motion::findChillSpot(world, glm::vec3(0.0f), 0.0f, rig, false, 1u);
            check(spot.pose == Chill::ArmsFolded, "open ground, wet: stands easy with his arms folded", double(int(spot.pose)));
            float fastest = 0.0f;
            HumanoidPose prev = sandbox::motion::chillPose(spot, 20.0f, 2u, rig, glm::vec3(0.0f), face);
            for (int k = 1; k <= 600; ++k) {
                const float t = 20.0f + float(k) / 60.0f;
                const HumanoidPose cur = sandbox::motion::chillPose(spot, t, 2u, rig, glm::vec3(0.0f), face);
                for (int b = 0; b < BoneCount; ++b)
                    fastest = std::max(fastest, glm::angle(glm::inverse(prev.local[size_t(b)]) * cur.local[size_t(b)]) * 60.0f);
                prev = cur;
            }
            check(fastest < 0.6f, "settled: nothing moves faster than a slow shift (rad/s)", fastest);
        }
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
