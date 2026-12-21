// Animation foundation, headless: the 52-bone skeleton (hands, fingers,
// toes and helpers on top of the 14 physics bones), hand grips, pose layers
// with bone masks, additive poses, inertialization and two-bone IK.

#include "Animation.h"
#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "Player.h"
#include "combat/Weapons.h"
#include "motion/ClimbAboard.h"
#include "motion/Emotes.h"
#include "motion/Hands.h"
#include "motion/Matching.h"
#include "motion/Motion.h"
#include "story/MissionVoice.h"
#include "voice/LipSync.h"

#include <redline/Skinning.h>
#include <redline/anim/MotionMatching.h>
#include <redline/anim/PoseBlend.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

using namespace redline::physics;
using namespace redline::anim;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failures;
}

float angleBetween(const glm::quat& a, const glm::quat& b)
{
    return 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(glm::normalize(a), glm::normalize(b)))));
}

float poseDistance(const HumanoidPose& a, const HumanoidPose& b)
{
    float worst = 0.0f;
    for (int k = 0; k < BoneCount; ++k)
        worst = std::max(worst, angleBetween(a.local[size_t(k)], b.local[size_t(k)]));
    return worst;
}

HumanoidPose bent(float t)
{
    HumanoidPose p;
    p.local[Spine] = glm::angleAxis(0.2f * t, glm::vec3(1, 0, 0));
    p.local[UpperArmL] = glm::angleAxis(0.9f * t, glm::vec3(0, 0, 1));
    p.local[ForeArmL] = glm::angleAxis(-1.1f * t, glm::vec3(1, 0, 0));
    p.local[ThighR] = glm::angleAxis(-0.7f * t, glm::vec3(1, 0, 0));
    p.local[ShinR] = glm::angleAxis(1.0f * t, glm::vec3(1, 0, 0));
    p.pelvisOffset = glm::vec3(0.0f, -0.1f * t, 0.0f);
    return p;
}

} // namespace

int main()
{
    HumanoidRig rig;
    const glm::vec3 feet(3.0f, 0.0f, -2.0f);
    const glm::quat facing = glm::angleAxis(0.6f, glm::vec3(0, 1, 0));

    // --- Skeleton ---
    check(kSkeletonBones == 52, "skeleton has 52 bones", kSkeletonBones);
    int named = 0;
    for (int b = 0; b < kSkeletonBones; ++b)
        named += skeletonBoneName(b) && *skeletonBoneName(b) ? 1 : 0;
    check(named == kSkeletonBones, "every bone has a name", named);
    {
        std::array<BoneTransform, BoneCount> core;
        rig.poseToWorld(HumanoidPose{}, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), core);
        std::array<BoneTransform, DetailCount> detail;
        detailTransforms(core, DetailPose{}, defaultDetailRig(), detail);
        const glm::vec3 handL = detail[HandL].position, handR = detail[HandR].position;
        check(handL.x > 0.1f && handR.x < -0.1f, "left hand on the left, right on the right", handL.x - handR.x);
        check(std::abs(handL.x + handR.x) < 1e-3f && std::abs(handL.y - handR.y) < 1e-3f, "hands mirror each other", handL.x + handR.x);
        check(handL.y > 0.7f && handL.y < 1.0f, "hands hang at the hip (m)", handL.y);
        const float finger = glm::length(detail[MiddleL3].position - detail[HandL].position);
        check(finger > 0.10f && finger < 0.20f, "middle fingertip joint 10-20 cm from the wrist", finger);
        check(detail[ToeL].position.z > core[FootL].position.z + 0.08f, "toes in front of the ankle", detail[ToeL].position.z);
        check(detail[Neck].position.y > core[Chest].position.y, "neck above the chest", detail[Neck].position.y);
    }
    {
        // inverseBind round trip: offsets recovered from a skin's inverse binds.
        const DetailRig& def = defaultDetailRig();
        std::vector<glm::mat4> ib(size_t(20 + DetailCount), glm::mat4(1.0f));
        for (int b = 0; b < BoneCount; ++b)
            ib[size_t(b)] = glm::translate(glm::mat4(1.0f), -rig.restJoint(b));
        for (int d = 0; d < DetailCount; ++d) {
            const int parent = detailBone(d).parent;
            const glm::mat4& p = parent < BoneCount ? ib[size_t(parent)] : ib[size_t(20 + parent - BoneCount)];
            ib[size_t(20 + d)] = glm::translate(glm::mat4(1.0f), -def.offset[size_t(d)]) * p;
        }
        const DetailRig r = DetailRig::fromInverseBind(ib, 20, 1.0f);
        float worst = 0.0f;
        for (int d = 0; d < DetailCount; ++d)
            worst = std::max(worst, glm::length(r.offset[size_t(d)] - def.offset[size_t(d)]));
        check(r.valid && worst < 1e-4f, "detail offsets come back out of inverse binds", worst);
    }

    // --- Grips ---
    {
        std::array<BoneTransform, BoneCount> core;
        rig.poseToWorld(HumanoidPose{}, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), core);
        auto tipToPalm = [&](Grip g, Side s, int finger) {
            DetailPose p;
            p.hand(s) = gripPose(g, s);
            std::array<BoneTransform, DetailCount> d;
            detailTransforms(core, p, defaultDetailRig(), d);
            const BoneTransform sock = gripSocket(d, s);
            return glm::length(d[size_t(fingerBone(s, finger, 2))].position - sock.position);
        };
        const float open = tipToPalm(Grip::Open, Side::Left, 2), fist = tipToPalm(Grip::Fist, Side::Left, 2);
        check(fist < open - 0.02f, "a fist pulls the fingertips into the palm (m closer)", open - fist);
        check(tipToPalm(Grip::Point, Side::Right, 1) > tipToPalm(Grip::Fist, Side::Right, 1) + 0.02f, "pointing leaves the index out",
              tipToPalm(Grip::Point, Side::Right, 1));
        check(std::abs(tipToPalm(Grip::Cup, Side::Left, 3) - tipToPalm(Grip::Cup, Side::Right, 3)) < 1e-3f, "grips mirror left/right",
              tipToPalm(Grip::Cup, Side::Left, 3));
        int distinct = 0;
        for (int g = 0; g < int(Grip::Count); ++g) {
            float nearest = 10.0f;
            const HandPose a = gripPose(Grip(g), Side::Right);
            for (int h = 0; h < int(Grip::Count); ++h) {
                if (h == g)
                    continue;
                const HandPose b = gripPose(Grip(h), Side::Right);
                float diff = angleBetween(a.hand, b.hand);
                for (size_t j = 0; j < a.finger.size(); ++j)
                    diff += angleBetween(a.finger[j], b.finger[j]);
                nearest = std::min(nearest, diff);
            }
            distinct += nearest > 0.2f ? 1 : 0;
        }
        check(distinct == int(Grip::Count), "every grip is its own hand shape", distinct);
    }

    // --- Grips easing, and who holds what ---
    {
        GripState g;
        g.set(Grip::Fist);
        g.step(0.09f);
        const HandPose mid = g.pose(Side::Right), fist = gripPose(Grip::Fist, Side::Right), relaxed = gripPose(Grip::Relaxed, Side::Right);
        const float toFist = angleBetween(mid.finger[4], fist.finger[4]), toRelaxed = angleBetween(mid.finger[4], relaxed.finger[4]);
        check(toFist > 0.05f && toRelaxed > 0.05f, "a hand closes over a few frames, not at once", toFist);
        g.step(1.0f);
        check(angleBetween(g.pose(Side::Right).finger[4], fist.finger[4]) < 1e-4f, "and ends in the grip", g.t);
        g.set(Grip::Relaxed);
        g.step(0.05f);
        g.set(Grip::Fist); // changing its mind half way
        check(g.t > 0.5f && g.to == Grip::Fist, "turning back mid-way doesn't jump", g.t);

        using sandbox::motion::gripsForProp;
        using sandbox::motion::gripsForWeapon;
        check(gripsForProp(sandbox::motion::Prop::Phone, false).right == Grip::Phone &&
                  gripsForProp(sandbox::motion::Prop::Phone, true).left == Grip::Phone,
              "a phone sits in the right hand (left for the left-handed)", 0.0);
        check(gripsForProp(sandbox::motion::Prop::Cigarette, false).right == Grip::Cigarette, "a cigarette between two fingers", 0.0);
        check(gripsForProp(sandbox::motion::Prop::Broom, false).left == Grip::Handle, "a broom in both hands", 0.0);
        const auto rifle = gripsForWeapon(int(sandbox::combat::WeaponId::Rifle));
        check(rifle.right == Grip::Pistol && rifle.left == Grip::Rifle, "a rifle: trigger hand and support hand", 0.0);
    }

    // --- Layers and additive ---
    {
        HumanoidPose base = bent(0.0f), over = bent(1.0f);
        HumanoidPose layered = base;
        layerPose(layered, over, BoneMask::arm(Side::Left), 1.0f);
        check(angleBetween(layered.local[UpperArmL], over.local[UpperArmL]) < 1e-4f &&
                  angleBetween(layered.local[ThighR], base.local[ThighR]) < 1e-4f,
              "an arm layer moves the arm and leaves the legs", angleBetween(layered.local[UpperArmL], base.local[UpperArmL]));
        HumanoidPose half = base;
        layerPose(half, over, BoneMask::full(), 0.5f);
        check(std::abs(angleBetween(half.local[UpperArmL], base.local[UpperArmL]) - 0.45f) < 1e-3f, "half weight goes half way",
              angleBetween(half.local[UpperArmL], base.local[UpperArmL]));

        HumanoidPose delta;
        makeAdditive(over, base, delta);
        HumanoidPose added = base;
        addAdditive(added, delta, 1.0f);
        check(poseDistance(added, over) < 1e-4f, "an additive on its own reference gives the pose back", poseDistance(added, over));
        HumanoidPose other = bent(0.4f);
        HumanoidPose zero = other;
        addAdditive(zero, delta, 0.0f);
        check(poseDistance(zero, other) < 1e-5f, "an additive at weight 0 changes nothing", poseDistance(zero, other));
    }

    // --- Inertialization ---
    {
        PoseInertializer inert;
        inert.halflife = 0.1f;
        const float dt = 1.0f / 60.0f;
        // Old source: arm swinging up; then switch to a still, different pose.
        HumanoidPose out;
        for (int f = 0; f < 30; ++f) {
            out = bent(float(f) / 60.0f);
            inert.update(out, dt);
        }
        const HumanoidPose lastOld = out;
        inert.transition();
        const HumanoidPose target = bent(-0.3f);
        out = target;
        inert.update(out, dt);
        check(poseDistance(out, lastOld) < 0.05f, "no snap on the switch (rad)", poseDistance(out, lastOld));
        float worstStep = 0.0f;
        HumanoidPose prev = out;
        for (int f = 0; f < 60; ++f) {
            out = target;
            inert.update(out, dt);
            worstStep = std::max(worstStep, poseDistance(out, prev));
            prev = out;
        }
        check(worstStep < 0.08f, "the change spreads over frames (largest step, rad)", worstStep);
        check(poseDistance(out, target) < 0.01f, "after a second it is the new pose", poseDistance(out, target));
        for (int f = 0; f < 120; ++f) {
            out = target;
            inert.update(out, dt);
        }
        check(!inert.active(), "and the inertializer goes quiet", poseDistance(out, target));
    }

    // --- Two-bone IK ---
    {
        HumanoidPose pose;
        std::array<BoneTransform, BoneCount> world;
        rig.poseToWorld(pose, feet, facing, world);
        const glm::vec3 shoulder = world[UpperArmL].position;
        const glm::vec3 forward = facing * glm::vec3(0, 0, 1);
        const glm::vec3 target = shoulder + forward * 0.35f + glm::vec3(0.0f, -0.15f, 0.0f);
        const glm::vec3 hint = shoulder + facing * glm::vec3(0.4f, -0.3f, -0.3f);
        const float miss = solveArmIK(rig, pose, feet, facing, Side::Left, target, hint, 1.0f);
        check(miss < 0.005f, "the hand reaches a cup in front (m off)", miss);
        rig.poseToWorld(pose, feet, facing, world);
        const glm::vec3 elbow = world[ForeArmL].position;
        check(glm::dot(elbow - shoulder, facing * glm::vec3(1, 0, 0)) > 0.0f, "the elbow bends out toward the hint",
              glm::dot(elbow - shoulder, facing * glm::vec3(1, 0, 0)));
        check(std::abs(glm::length(elbow - shoulder) - rig.restOffset(ForeArmL).y * -1.0f) < 1e-3f, "bones keep their length",
              glm::length(elbow - shoulder));

        HumanoidPose far;
        const float out = solveArmIK(rig, far, feet, facing, Side::Right, shoulder + forward * 3.0f, shoulder, 1.0f);
        check(out > 2.0f && out < 2.7f, "out of reach: stretched toward it (m short)", out);

        HumanoidPose leg;
        rig.poseToWorld(leg, feet, facing, world);
        const glm::vec3 ankle = world[FootL].position;
        const glm::vec3 kerb = ankle + glm::vec3(0.0f, 0.15f, 0.0f) + forward * 0.1f;
        const float legMiss = solveLegIK(rig, leg, feet, facing, Side::Left, kerb, ankle + forward * 1.0f + glm::vec3(0, 0.5f, 0), 1.0f);
        rig.poseToWorld(leg, feet, facing, world);
        check(legMiss < 0.005f, "a foot steps up onto a kerb (m off)", legMiss);
        check(glm::dot(world[ShinL].position - world[ThighL].position, forward) > 0.0f, "the knee bends forward",
              glm::dot(world[ShinL].position - world[ThighL].position, forward));

        HumanoidPose partial;
        solveArmIK(rig, partial, feet, facing, Side::Left, target, hint, 0.5f);
        check(angleBetween(partial.local[UpperArmL], glm::quat(1, 0, 0, 0)) > 0.05f &&
                  angleBetween(partial.local[UpperArmL], pose.local[UpperArmL]) > 0.05f,
              "half-weight IK goes part way", angleBetween(partial.local[UpperArmL], pose.local[UpperArmL]));
    }

    // --- Fighting from cover ---
    {
        std::printf("Fighting from cover:\n");
        const glm::quat id(1, 0, 0, 0);
        auto worldOf = [&](const HumanoidPose& pose) {
            std::array<BoneTransform, BoneCount> w;
            rig.poseToWorld(pose, glm::vec3(0.0f), id, w);
            return w;
        };
        HumanoidPose stand;
        const auto base = worldOf(stand);
        // Right is -x for someone facing +z (hands check above).
        HumanoidPose leanR = stand, leanL = stand;
        sandbox::coverLean(leanR, 1.0f, 1.0f, 0.0f);
        sandbox::coverLean(leanL, -1.0f, 1.0f, 0.0f);
        const float outR = base[Head].position.x - worldOf(leanR)[Head].position.x;
        const float outL = worldOf(leanL)[Head].position.x - base[Head].position.x;
        check(outR > 0.08f && outL > 0.08f, "leaning out past a corner moves the head out that way (m)", std::min(outR, outL));
        HumanoidPose hideLow = stand;
        sandbox::coverHide(hideLow, true, 0.0f);
        const auto hl = worldOf(hideLow);
        check(hl[Head].position.y < base[Head].position.y - 0.02f, "head down behind low cover",
              base[Head].position.y - hl[Head].position.y);
        check(hl[ForeArmR].position.y > hl[UpperArmR].position.y - 0.35f && hl[ForeArmR].position.z > 0.0f,
              "gun tucked in at the chest between peeks", hl[ForeArmR].position.y);
        // The reload: off hand down to the belt mid-way, back on the gun at the end.
        auto offHand = [&](float t) {
            HumanoidPose r = stand;
            sandbox::coverReload(r, t);
            const auto w = worldOf(r);
            return w[ForeArmL].position + (w[ForeArmL].rotation * glm::vec3(0.0f, -0.26f, 0.0f));
        };
        const glm::vec3 h0 = offHand(0.0f), hMid = offHand(0.38f), h1 = offHand(1.0f);
        check(hMid.y < h0.y - 0.15f, "reload: off hand drops to the belt for a magazine (m)", h0.y - hMid.y);
        check(glm::length(h1 - h0) < 0.02f, "reload: ends with both hands back on the gun", glm::length(h1 - h0));
        float worst = 0.0f;
        glm::vec3 prev = h0;
        for (int i = 1; i <= 60; ++i) {
            const glm::vec3 h = offHand(float(i) / 60.0f);
            worst = std::max(worst, glm::length(h - prev));
            prev = h;
        }
        check(worst < 0.06f, "reload: the hand moves smoothly (largest step in 1/60, m)", worst);
        HumanoidPose blind = stand;
        sandbox::coverBlindFire(blind, true, 1.0f, 0.0f);
        const auto bw = worldOf(blind);
        const glm::vec3 gunHand = bw[ForeArmR].position + bw[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
        check(gunHand.y > bw[Head].position.y + 0.1f, "blind fire over low cover: the gun up above the head", gunHand.y - bw[Head].position.y);
        auto blindHigh = [&](float side) {
            HumanoidPose b = stand;
            sandbox::coverBlindFire(b, false, side, 0.0f);
            const auto w = worldOf(b);
            return w[ForeArmR].position + w[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
        };
        const glm::vec3 restHand = base[ForeArmR].position + base[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
        const glm::vec3 outRight = blindHigh(1.0f), outLeft = blindHigh(-1.0f);
        std::printf("    blind fire round a corner: right %.2f %.2f %.2f, left %.2f %.2f %.2f\n", outRight.x, outRight.y, outRight.z,
                    outLeft.x, outLeft.y, outLeft.z);
        check(outRight.x < restHand.x - 0.1f && outLeft.x > restHand.x + 0.25f && outRight.z > 0.3f && outLeft.z > 0.3f,
              "blind fire round a corner: the gun out past the edge on that side", outLeft.x - outRight.x);
        HumanoidPose aim = stand, kicked = stand;
        sandbox::aimTwoHands(aim, 0.0f);
        sandbox::aimTwoHands(kicked, 0.0f);
        sandbox::gunKick(kicked, 0.04f);
        const auto aw = worldOf(aim), kw = worldOf(kicked);
        const glm::vec3 a0 = aw[ForeArmR].position + aw[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
        const glm::vec3 a1 = kw[ForeArmR].position + kw[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
        check(a1.y > a0.y + 0.02f, "a shot kicks the muzzle up (m)", a1.y - a0.y);
    }

    // --- Deep snow and mud slow the gait ---
    {
        std::printf("Deep snow and mud:\n");
        const float dry = sandbox::sinkSpeedScale(0.0f, 0.0f);
        const float ankle = sandbox::sinkSpeedScale(0.12f, 0.0f);
        const float knee = sandbox::sinkSpeedScale(0.45f, 0.0f);
        const float mud = sandbox::sinkSpeedScale(0.0f, 1.0f);
        check(std::fabs(dry - 1.0f) < 1e-4f, "bare ground keeps full speed", dry);
        check(ankle > 0.75f && ankle < 0.9f, "ankle-deep snow slows a little", ankle);
        check(knee > 0.5f && knee < 0.65f, "knee-deep snow near halves the pace", knee);
        check(mud > 0.6f && mud < 0.7f, "thick mud drags a third off", mud);
        check(sandbox::sinkSpeedScale(5.0f, 1.0f) > 0.2f, "never stuck dead in a drift", sandbox::sinkSpeedScale(5.0f, 1.0f));
    }

    // --- Front crawl: breathing to the side ---
    {
        std::printf("Front crawl:\n");
        const glm::quat lie = glm::angleAxis(1.35f, glm::vec3(1, 0, 0)); // face down, flat out
        auto at = [&](float stroke, std::array<BoneTransform, BoneCount>& w) {
            rig.poseToWorld(sandbox::swimPose(stroke, 1.0f, 0.0f), glm::vec3(0.0f), lie, w);
        };
        std::array<BoneTransform, BoneCount> down{}, breath{}, other{};
        const float pi = 3.1415927f;
        at(0.3f * pi, down);           // arms mid-stroke, no breath
        at(1.3f * pi, breath);         // even cycle: the right arm coming out, the breath
        at(2.0f * pi + 1.3f * pi, other); // odd cycle: the same arms, face stays down
        auto face = [](const std::array<BoneTransform, BoneCount>& w) { return w[Head].rotation * glm::vec3(0, 0, 1); };
        const glm::vec3 across = breath[UpperArmR].position - breath[UpperArmL].position;
        check(face(down).y < -0.5f, "face down in the water between breaths (face dir y)", face(down).y);
        check(face(breath).y > face(other).y + 0.3f, "turns up to breathe every other stroke (face y gain)", face(breath).y - face(other).y);
        check(glm::dot(face(breath), glm::normalize(across)) > 0.2f, "to the side the body rolls up on", glm::dot(face(breath), glm::normalize(across)));
        check(breath[UpperArmR].position.y > breath[UpperArmL].position.y, "the breathing side's shoulder is up (m)",
              breath[UpperArmR].position.y - breath[UpperArmL].position.y);
    }

    // --- Climbing aboard a boat: hands stay on the gunwale, feet end on the deck ---
    {
        std::printf("Climbing aboard:\n");
        sandbox::water::BoatGrip g;
        g.point = {0.0f, 0.9f, 1.2f};  // the rail, 0.9 m over the water (y 0)
        g.normal = {0.0f, 0.0f, 1.0f}; // outboard toward +z
        g.standAt = {0.0f, 0.35f, 0.7f};
        g.freeboard = 0.9f;
        const glm::mat4 deck(1.0f);
        float worstHand = 0.0f;
        for (float t : {0.4f, 0.9f, 1.2f, 1.5f, 1.8f, 2.1f}) {
            HumanoidPose pose;
            glm::vec3 feetAt;
            glm::quat face;
            sandbox::motion::climbAboardPose(t, g, deck, rig, pose, feetAt, face);
            std::array<BoneTransform, BoneCount> core;
            rig.poseToWorld(pose, feetAt, face, core);
            std::array<BoneTransform, DetailCount> detail;
            detailTransforms(core, DetailPose{}, defaultDetailRig(), detail);
            for (int h : {int(HandL), int(HandR)}) {
                const glm::vec3 p = detail[size_t(h)].position;
                worstHand = std::max(worstHand, std::abs(p.y - g.point.y) + std::max(0.0f, std::abs(p.z - g.point.z) - 0.1f));
                if (std::getenv("CLIMB_DEBUG"))
                    std::printf("    t %.1f hand %d at (%.2f %.2f %.2f)\n", t, h, p.x, p.y, p.z);
            }
        }
        check(worstHand < 0.18f, "hands on the gunwale from the hang to rolling in (worst m off)", worstHand);
        HumanoidPose pose;
        glm::vec3 feetAt;
        glm::quat face;
        sandbox::motion::climbAboardPose(sandbox::motion::kClimbAboardTime, g, deck, rig, pose, feetAt, face);
        check(glm::length(feetAt - g.standAt) < 0.05f, "standing on the deck at the end (m off)", glm::length(feetAt - g.standAt));
    }

    // --- Selfie gestures in the shot ---
    {
        std::printf("Selfie gestures:\n");
        const glm::quat facing(1, 0, 0, 0); // facing +z, toward the lens
        const glm::vec3 feet(0.0f), up(0, 1, 0), f(0, 0, -1); // f: the follow camera looking back at him
        const char* names[] = {"smile", "peace", "thumbs up", "point", "tough", "wave"};
        for (int g = 1; g <= 5; ++g) {
            HumanoidPose pose;
            std::array<BoneTransform, BoneCount> w;
            glm::vec3 lens(0.0f), camPos(0.0f), camAt(0.0f);
            for (int pass = 0; pass < 3; ++pass) { // the lens follows last frame's body, as in the game
                rig.poseToWorld(pose, feet, facing, w);
                const glm::vec3 eye = w[Head].position + up * 0.12f;
                glm::vec3 outward = w[UpperArmR].position - w[Chest].position;
                outward.y = 0.0f;
                outward = glm::normalize(outward);
                const glm::vec3 reach = glm::normalize(-f * 0.82f + up * 0.5f + outward * 0.12f);
                lens = w[UpperArmR].position + reach * 0.53f;
                const glm::vec3 phoneUp = glm::normalize(up - reach * glm::dot(up, reach));
                camPos = lens + phoneUp * 0.1f + glm::normalize(eye - lens) * 0.03f;
                camAt = eye - up * 0.07f;
                pose = HumanoidPose{};
                sandbox::motion::applyPhoneCamera(2, g, 0.3f, lens, rig, pose, feet, facing, 1.0f);
            }
            rig.poseToWorld(pose, feet, facing, w);
            const auto grips = sandbox::motion::phoneCameraGrips(2, g);
            DetailPose dp;
            dp.left = gripPose(grips.left, Side::Left);
            dp.right = gripPose(grips.right, Side::Right);
            std::array<BoneTransform, DetailCount> d;
            detailTransforms(w, dp, defaultDetailRig(), d);
            const glm::mat4 vp = glm::perspective(glm::radians(56.0f), 16.0f / 9.0f, 0.05f, 50.0f) * glm::lookAt(camPos, camAt, up);
            float worst = 0.0f;
            for (const int b : {int(HandL), int(ThumbL3), int(IndexL3), int(MiddleL3)}) {
                const glm::vec4 c = vp * glm::vec4(d[size_t(b)].position, 1.0f);
                const float out = c.w <= 0.0f ? 9.0f : std::max(std::abs(c.x / c.w), std::abs(c.y / c.w));
                worst = std::max(worst, out);
                if (std::getenv("SELFIE_DEBUG")) {
                    const glm::vec4 v = glm::lookAt(camPos, camAt, up) * glm::vec4(d[size_t(b)].position, 1.0f);
                    std::printf("      bone %d view %.2f %.2f %.2f ndc %.2f %.2f\n", b, v.x, v.y, v.z, c.x / c.w, c.y / c.w);
                }
            }
            if (std::getenv("SELFIE_DEBUG")) {
                const glm::vec4 hv = glm::lookAt(camPos, camAt, up) * glm::vec4(w[Head].position, 1.0f);
                std::printf("      head view %.2f %.2f %.2f; shoulderL %.2f %.2f %.2f\n", hv.x, hv.y, hv.z, w[UpperArmL].position.x,
                            w[UpperArmL].position.y, w[UpperArmL].position.z);
            }
            std::printf("    %-10s farthest finger at %.2f of the frame's half-size\n", names[g], worst);
            check(worst < 0.85f, (std::string("selfie ") + names[g] + ": the gesture hand inside the viewfinder's corners").c_str(), worst);
        }
    }

    // --- Lip sync ---
    {
        using namespace sandbox::voice;
        std::printf("Lip sync:\n");
        // A made-up line: quiet, a loud open vowel, a lips-shut gap, a hiss, quiet.
        const float rate = 22050.0f;
        std::vector<float> line;
        uint32_t noise = 12345u;
        auto rnd = [&] {
            noise = noise * 1664525u + 1013904223u;
            return float(noise >> 8) / float(1u << 24) * 2.0f - 1.0f;
        };
        auto silence = [&](float sec) { line.insert(line.end(), size_t(sec * rate), 0.0f); };
        auto vowel = [&](float sec, float loud) {
            for (size_t i = 0, n = size_t(sec * rate); i < n; ++i) {
                const float t = float(i) / rate;
                float v = 0.0f;
                for (int h = 1; h <= 20; ++h) { // a 120 Hz voice, formants near 700 and 1200 Hz
                    const float f = 120.0f * float(h);
                    const float g = std::exp(-std::pow((f - 700.0f) / 250.0f, 2.0f)) + 0.6f * std::exp(-std::pow((f - 1200.0f) / 300.0f, 2.0f)) + 0.05f;
                    v += g * std::sin(6.2831853f * f * t);
                }
                line.push_back(v * 0.25f * loud);
            }
        };
        auto hiss = [&](float sec) {
            float prev = 0.0f;
            for (size_t i = 0, n = size_t(sec * rate); i < n; ++i) {
                const float w = rnd();
                line.push_back((w - prev) * 0.12f); // white noise tipped up: an "s"
                prev = w;
            }
        };
        silence(0.3f);
        vowel(0.3f, 1.0f);
        silence(0.05f);
        vowel(0.25f, 1.0f);
        hiss(0.2f);
        silence(0.3f);
        const LipTrack track = analyseSpeech(line.data(), line.size(), rate);
        std::string seq;
        for (const VisemeKey& k : track.keys)
            seq += std::string(toString(k.shape)) + "@" + std::to_string(int(k.time * 100.0f)) + " ";
        std::printf("    %s\n", seq.c_str());
        auto shapeAt = [&](float t) {
            Viseme v = Viseme::X;
            for (const VisemeKey& k : track.keys)
                if (k.time <= t)
                    v = k.shape;
            return v;
        };
        const Viseme open = shapeAt(0.45f);
        check(shapeAt(0.15f) == Viseme::X, "quiet before the line: lips at rest", double(int(shapeAt(0.15f))));
        check(open == Viseme::C || open == Viseme::D, "a loud vowel opens the mouth (C or D)", double(int(open)));
        check(shapeAt(0.625f) == Viseme::A, "a short gap between sounds closes the lips (A)", double(int(shapeAt(0.625f))));
        check(shapeAt(1.0f) == Viseme::B, "a hiss: teeth together (B)", double(int(shapeAt(1.0f))));
        check(shapeAt(1.3f) == Viseme::X, "quiet after: back to rest", double(int(shapeAt(1.3f))));
        float worst = 0.0f;
        for (float t = 0.0f; t < track.length; t += 0.005f) {
            const VisemeWeights w = sampleLips(track, t);
            float sum = 0.0f;
            for (float x : w)
                sum += x;
            worst = std::max(worst, std::abs(sum - 1.0f));
        }
        check(worst < 1e-4f, "the blended shapes always add up to one", worst);
        const VisemeWeights mid = sampleLips(parseLipText("0.00\tX\n0.20\tD\n0.50\tA\n0.60\tX\n"), 0.44f);
        check(mid[size_t(Viseme::D)] > 0.2f && mid[size_t(Viseme::A)] > 0.2f, "co-articulation: already closing for the M at 0.5 s (at 0.44 s)",
              mid[size_t(Viseme::A)]);
        const LipTrack rhubarb = parseLipText("0.00\tX\n0.05\tB\n0.12\tG\n0.30\tX\n");
        check(rhubarb.keys.size() == 4 && rhubarb.keys[2].shape == Viseme::G && std::abs(rhubarb.length - 0.3f) < 1e-5f,
              "reads Rhubarb Lip Sync's output", double(rhubarb.keys.size()));
        int notMouth = 0;
        for (size_t v = 1; v < kVisemeCount; ++v)
            for (const VisemeUnit& u : visemeUnits(Viseme(v)))
                if (u.unit[0] && std::string(u.unit).rfind("mouth-", 0) != 0)
                    ++notMouth;
        check(notMouth == 0, "mouth shapes move only the mouth's units", notMouth);
        // tools/voice/make_lips.py names the .lip files the same way.
        check(sandbox::story::MissionVoice::lipName("Varrano's fuel trucks, fill!") == "d7ecd97271ebd0e2",
              "lip file names match tools/voice/make_lips.py", 0);
    }

    // --- Motion matching ---
    if (const MotionDatabase* db = sandbox::motion::matchingDatabase()) {
        check(db->size() > 20000, "the matching database holds the takes (frames)", db->size());
        if (const char* probe = std::getenv("MM_PROBE"))
            for (int c = 0; c < db->clipCount(); ++c)
                if (db->clip(c).name == probe)
                    for (int k = 0; k < int(db->clip(c).frames.size()); k += 3) {
                        float f[MatchFeatures::kDims];
                        db->rawFeatures(db->index(c, k), f);
                        const auto& e = db->entry(db->index(c, k));
                        std::printf("      %3d footy %5.3f %5.3f hipv %5.2f %5.2f fut %5.2f %5.2f %5.2f footvz %5.2f %5.2f s%d c%d%d\n", k, f[1], f[4], f[12], f[14],
                                    f[16], f[18], f[20], f[8], f[11], e.searchable, e.contact[0], e.contact[1]);
                    }
        // From standing, asked to walk straight ahead: a frame heading forward.
        {
            DesiredTrajectory want = predictTrajectory(glm::vec3(0.0f), glm::vec3(0, 0, 1.5f), 13.0f, 0.0f, 0.0f, 11.0f);
            MotionMatcher m;
            HumanoidPose out;
            m.update(*db, want, glm::vec3(0.0f), 1.0f / 60.0f, out);
            float raw[MatchFeatures::kDims];
            db->rawFeatures(m.current(), raw);
            check(raw[MatchFeatures::kTrajPos + 5] > 0.6f && std::abs(raw[MatchFeatures::kTrajPos + 4]) < 0.4f,
                  "asked to walk ahead, it picks a frame heading ahead (m in 1 s)", raw[MatchFeatures::kTrajPos + 5]);
            // Asked to turn round on the spot: a frame whose facing swings round.
            DesiredTrajectory turn = predictTrajectory(glm::vec3(0.0f), glm::vec3(0.0f), 13.0f, 0.0f, 3.0f, 11.0f);
            MotionMatcher t;
            t.update(*db, turn, glm::vec3(0.0f), 1.0f / 60.0f, out);
            db->rawFeatures(t.current(), raw);
            const float facing = std::atan2(raw[MatchFeatures::kTrajDir + 4], raw[MatchFeatures::kTrajDir + 5]);
            check(std::abs(facing) > 1.5f, "asked to turn round, it picks a frame that turns (rad in 1 s)", facing);
            check(glm::length(glm::vec2(raw[MatchFeatures::kTrajPos + 4], raw[MatchFeatures::kTrajPos + 5])) < 1.2f,
                  "...without walking off (m)", glm::length(glm::vec2(raw[MatchFeatures::kTrajPos + 4], raw[MatchFeatures::kTrajPos + 5])));
        }
        // A search is cheap enough to run for many people.
        {
            DesiredTrajectory want = predictTrajectory(glm::vec3(0, 0, 1.2f), glm::vec3(2.0f, 0, 2.0f), 13.0f, 0.0f, 0.8f, 11.0f);
            float q[MatchFeatures::kDims];
            db->rawFeatures(db->size() / 3, q);
            for (int s = 0; s < 3; ++s) {
                q[MatchFeatures::kTrajPos + 2 * s] = want.position[size_t(s)].x;
                q[MatchFeatures::kTrajPos + 2 * s + 1] = want.position[size_t(s)].y;
                q[MatchFeatures::kTrajDir + 2 * s] = want.direction[size_t(s)].x;
                q[MatchFeatures::kTrajDir + 2 * s + 1] = want.direction[size_t(s)].y;
            }
            db->normalize(q);
            const auto t0 = std::chrono::steady_clock::now();
            float c = 0.0f;
            int found = 0;
            for (int k = 0; k < 50; ++k)
                found += db->search(q, c) >= 0 ? 1 : 0;
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 50.0;
            std::printf("      search: %.0f us\n", us);
            check(found == 50 && us < 3000.0, "one search takes under 3 ms (us)", us);
        }
        // Teo's movement model driven through a walk, a jog, a hard turn, a
        // stop and a turn on the spot: smooth, planted, and it really changes clip.
        {
            HumanoidRig body;
            MotionMatcher m;
            if (std::getenv("MM_NOINERTIA"))
                m.inertia.halflife = 0.001f;
            glm::vec3 pos(0.0f), vel(0.0f);
            float yaw = 0.0f;
            HumanoidPose last;
            bool haveLast = false;
            float worstJump = 0.0f, slip = 0.0f, walked = 0.0f;
            std::array<BoneTransform, BoneCount> world, before;
            bool haveBefore = false;
            const float dt = 1.0f / 60.0f;
            for (int f = 0; f < 60 * 14; ++f) {
                const float t = f * dt;
                glm::vec3 wish(0.0f);
                if (t < 3.0f) wish = glm::vec3(0, 0, 1.5f);                 // walk
                else if (t < 6.0f) wish = glm::vec3(0, 0, 3.6f);            // jog
                else if (t < 9.0f) wish = glm::vec3(3.6f, 0, 0);            // hard right... (+x)
                else if (t < 11.0f) wish = glm::vec3(0.0f);                 // stop
                const float wantYaw = glm::length(wish) > 0.1f ? std::atan2(wish.x, wish.z) : (t < 11.0f ? yaw : 3.0f);
                // Player's law: snappy starts and turns; a stop follows the capture
                // (2.5-9 m/s² either way).
                const bool stopping = glm::length(wish) < 0.1f;
                const float accel = stopping ? 5.0f : 13.0f;
                if (stopping && glm::length(vel) > 0.05f) {
                    const float was = glm::length(vel);
                    const float own = glm::length(m.rootVelocity(*db));
                    vel *= std::clamp(own, std::max(0.0f, was - 9.0f * dt), std::max(0.0f, was - 2.5f * dt)) / was;
                } else {
                    const glm::vec3 d = wish - vel;
                    vel = glm::length(d) <= 13.0f * dt ? wish : vel + d * (13.0f * dt / glm::length(d));
                }
                float diff = std::fmod(wantYaw - yaw + 3.14159265f * 3.0f, 2.0f * 3.14159265f) - 3.14159265f;
                yaw += diff * std::min(1.0f, 11.0f * dt);
                pos += vel * dt;
                walked += glm::length(vel) * dt;
                const DesiredTrajectory want = predictTrajectory(vel, wish, accel, yaw, wantYaw, 11.0f);
                const glm::quat facing = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
                HumanoidPose pose;
                m.update(*db, want, glm::inverse(facing) * vel, dt, pose);
                m.lockFeet(*db, body, pose, pos, facing, dt);
                if (haveLast)
                    for (int b = 0; b < BoneCount; ++b) {
                        const float j = angleBetween(pose.local[size_t(b)], last.local[size_t(b)]);
                        if (j > 0.25f && std::getenv("MM_DEBUG"))
                            std::printf("      jump %.3f bone %d at %.2f s, clip %s frame %d\n", j, b, t,
                                        db->clip(db->entry(m.current()).clip).name.c_str(), db->entry(m.current()).frame);
                        worstJump = std::max(worstJump, j);
                    }
                last = pose;
                haveLast = true;
                body.poseToWorld(pose, pos, facing, world);
                const auto& e = db->entry(m.current());
                if (std::getenv("MM_TRACE") && f % 6 == 0)
                    std::printf("      t %.2f v %.2f clip %s %d rate %.2f\n", t, glm::length(vel), db->clip(e.clip).name.c_str(),
                                e.frame, m.playRate());
                if (haveBefore)
                    for (int s = 0; s < 2; ++s) {
                        const int a = s == 0 ? FootL : FootR;
                        if (e.contact[s])
                            slip += glm::length(glm::vec2(world[size_t(a)].position.x - before[size_t(a)].position.x,
                                                          world[size_t(a)].position.z - before[size_t(a)].position.z));
                    }
                before = world;
                haveBefore = true;
            }
            std::printf("      switches %d, worst jump %.3f rad/frame, slip %.3f m over %.1f m\n", m.switches(), worstJump, slip,
                        walked);
            check(m.switches() >= 4 && m.switches() < 14 * 6, "it moves between takes, not every search (switches)", m.switches());
            // (A running foot or knee moves up to ~0.5 rad a frame on its own; a cut
            // between takes without inertialization jumps well over 1.)
            check(worstJump < 0.6f, "no pops: largest bone change in one frame (rad)", worstJump);
            check(slip / std::max(walked, 1.0f) < 0.1f, "planted feet barely slide (m per m moved)", slip / std::max(walked, 1.0f));
        }
    } else {
        std::printf("[skip] no motion matching takes\n");
    }

    // --- Emotes: gestures from the emote wheel ---
    {
        using namespace sandbox::motion;
        auto handsFor = [&](Emote e, float t) {
            EmotePlay play;
            play.start(e);
            for (float x = 0.0f; x < t; x += 1.0f / 60.0f)
                play.step(1.0f / 60.0f);
            HumanoidPose pose;
            applyEmote(play, rig, pose, feet, facing);
            std::array<BoneTransform, BoneCount> core;
            rig.poseToWorld(pose, feet, facing, core);
            std::array<BoneTransform, DetailCount> detail;
            detailTransforms(core, DetailPose{}, defaultDetailRig(), detail);
            return std::make_pair(core, detail);
        };
        const glm::vec3 fwd = facing * glm::vec3(0, 0, 1);
        int named = 0;
        for (int e = 0; e < kEmoteCount; ++e)
            named += emoteInfo(Emote(e)).name && *emoteInfo(Emote(e)).name ? 1 : 0;
        check(named == kEmoteCount, "every emote has a name on the wheel", named);

        auto [restCore, restDetail] = handsFor(Emote::Wave, 0.0f);
        const float restHand = restDetail[HandR].position.y;
        auto [waveCore, waveDetail] = handsFor(Emote::Wave, 1.0f);
        check(waveDetail[HandR].position.y > waveCore[UpperArmR].position.y + 0.15f, "a wave lifts the right hand over the shoulder (m)",
              waveDetail[HandR].position.y - waveCore[UpperArmR].position.y);
        check(std::abs(waveDetail[HandL].position.y - restDetail[HandL].position.y) < 0.02f, "and leaves the left hand down",
              waveDetail[HandL].position.y - restDetail[HandL].position.y);
        check(restHand < waveCore[Pelvis].position.y + 0.1f, "before it fades in the hand still hangs", restHand);

        auto [hipCore, hipDetail] = handsFor(Emote::HandsOnHips, 1.0f);
        const float hipGap = std::abs(hipDetail[HandL].position.y - hipCore[Pelvis].position.y);
        check(hipGap < 0.2f, "hands on hips: the hands sit at the hips (m)", hipGap);

        auto [salCore, salDetail] = handsFor(Emote::Salute, 1.0f);
        check(glm::length(salDetail[HandR].position - salCore[Head].position) < 0.3f, "a salute brings the hand to the brow (m)",
              glm::length(salDetail[HandR].position - salCore[Head].position));

        auto [ptCore, ptDetail] = handsFor(Emote::Point, 1.2f);
        check(glm::dot(ptDetail[HandR].position - ptCore[UpperArmR].position, fwd) > 0.4f, "pointing reaches out in front (m)",
              glm::dot(ptDetail[HandR].position - ptCore[UpperArmR].position, fwd));

        EmotePlay once;
        once.start(Emote::ThumbsUp);
        int frames = 0;
        while (once.active() && frames < 600) {
            once.step(1.0f / 60.0f);
            ++frames;
        }
        check(!once.active() && frames > 100, "a short emote plays once and ends (frames)", frames);
        EmotePlay held;
        held.start(Emote::CrossArms);
        for (int i = 0; i < 600; ++i)
            held.step(1.0f / 60.0f);
        check(held.active() && held.blend > 0.99f, "arms crossed holds until you move", held.blend);
        held.stop();
        for (int i = 0; i < 120; ++i)
            held.step(1.0f / 60.0f);
        check(!held.active(), "and lets go when stopped", held.blend);
        check(emoteGrips(Emote::ThumbsUp, 0.5f).right == Grip::ThumbsUp, "thumbs up: the thumb is up", 0.0);
    }

    // --- The real body: hands and fingers skinned onto it ---
    {
        redline::SkinnedMeshData skin;
        std::string error;
        sandbox::CharacterLook look;
        if (!sandbox::loadHumanBody(rig, look, skin, &error)) {
            std::printf("[skip] the human body isn't there (%s)\n", error.c_str());
        } else {
            check(int(skin.inverseBind.size()) >= kSkeletonBones && skin.firstDetailBone == BoneCount && skin.detailRig,
                  "the body is skinned to the 52-bone skeleton", double(skin.inverseBind.size()));
            int onFingers = 0, onHelpers = 0;
            for (const redline::SkinWeights& w : skin.weights)
                for (int k = 0; k < 4; ++k)
                    if (w.weight[size_t(k)] > 0.3f) {
                        const int d = int(w.bone[size_t(k)]) - BoneCount;
                        onFingers += (d >= ThumbL1 && d <= PinkyL3) || (d >= ThumbR1 && d <= PinkyR3) ? 1 : 0;
                        onHelpers += d >= 0 && d < kHelperCount ? 1 : 0;
                    }
            check(onFingers > 200, "finger vertices follow finger bones", onFingers);
            check(onHelpers > 200, "neck, shoulders and mid-back follow their helper bones", onHelpers);

            // At rest the body is exactly where it was with 14 bones.
            std::array<BoneTransform, BoneCount> core;
            rig.poseToWorld(HumanoidPose{}, feet, facing, core);
            const glm::vec3 anchor = core[Pelvis].position;
            auto coreMatrices = [&](const std::array<BoneTransform, BoneCount>& c) {
                std::vector<glm::mat4> m(BoneCount);
                for (int b = 0; b < BoneCount; ++b)
                    m[size_t(b)] = glm::translate(glm::mat4(1.0f), c[size_t(b)].position - anchor) * glm::mat4_cast(c[size_t(b)].rotation);
                return m;
            };
            std::vector<glm::mat4> full = coreMatrices(core);
            sandbox::restHair(skin, full);
            std::vector<redline::Vertex> posed;
            redline::Bounds bounds;
            redline::skinVertices(skin, full, posed, bounds);
            redline::SkinnedMeshData folded = skin;
            for (redline::SkinWeights& w : folded.weights)
                for (auto& b : w.bone)
                    b = uint8_t(coreBoneOf(b));
            std::vector<glm::mat4> justCore = coreMatrices(core);
            std::vector<redline::Vertex> old;
            redline::skinVertices(folded, justCore, old, bounds);
            float worst = 0.0f;
            for (size_t i = 0; i < posed.size(); ++i)
                worst = std::max(worst, glm::length(posed[i].position - old[i].position));
            check(worst < 1e-4f, "at rest the skin hasn't moved (m)", worst);

            // A fist: the fingertips move, the forearm doesn't.
            DetailPose fist;
            fist.right = gripPose(Grip::Fist, Side::Right, *skin.detailRig);
            std::vector<glm::mat4> clenched = coreMatrices(core);
            sandbox::restHair(skin, clenched, &fist);
            std::vector<redline::Vertex> fisted;
            redline::skinVertices(skin, clenched, fisted, bounds);
            float tipMoved = 0.0f, armMoved = 0.0f, leftMoved = 0.0f;
            for (size_t i = 0; i < fisted.size(); ++i) {
                const redline::SkinWeights& w = skin.weights[i];
                const float moved = glm::length(fisted[i].position - posed[i].position);
                if (w.weight[0] > 0.9f && int(w.bone[0]) == int(BoneCount) + int(IndexR3))
                    tipMoved = std::max(tipMoved, moved);
                if (w.weight[0] > 0.9f && w.bone[0] == ForeArmR)
                    armMoved = std::max(armMoved, moved);
                if (w.weight[0] > 0.9f && int(w.bone[0]) == int(BoneCount) + int(IndexL3))
                    leftMoved = std::max(leftMoved, moved);
            }
            check(tipMoved > 0.04f, "a right fist curls the index fingertip in (m)", tipMoved);
            check(armMoved < 1e-4f && leftMoved < 1e-4f, "and leaves the forearm and the left hand alone", armMoved + leftMoved);
        }
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
