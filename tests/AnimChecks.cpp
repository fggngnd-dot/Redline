// Animation foundation, headless: the 52-bone skeleton (hands, fingers,
// toes and helpers on top of the 14 physics bones), hand grips, pose layers
// with bone masks, additive poses, inertialization and two-bone IK.

#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "combat/WeaponPose.h"
#include "combat/Weapons.h"
#include "combat/WeaponMeshes.h"
#include "motion/Emotes.h"
#include "motion/Hands.h"

#include <redline/Skinning.h>
#include <redline/anim/PoseBlend.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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

    // --- Held weapons: in the hand ---
    // The arm that aims a weapon puts the hand's own grip point (anim::gripSocket on that person's hand skeleton,
    // in the grip it's in) where the weapon is held, for hands of two sizes; the weapon and its muzzle are placed
    // from the same point. (Both went 36 cm down the forearm before, whatever the hand: they floated in front of it.)
    {
        using sandbox::combat::WeaponId;
        for (const float handSize : {1.0f, 0.93f}) {
            const DetailRig hands = defaultDetailRig().scaled(handSize);
            float worst = 0.0f;
            for (const WeaponId id : {WeaponId::Pistol, WeaponId::Rifle, WeaponId::Bat, WeaponId::Bow}) {
                for (const bool aiming : {false, true}) {
                    const sandbox::motion::GripPair g = sandbox::motion::gripsForWeapon(int(id));
                    DetailPose handPose;
                    handPose.left = gripPose(g.left, Side::Left, hands);
                    handPose.right = gripPose(g.right, Side::Right, hands);
                    sandbox::combat::WeaponHold hold;
                    hold.style = sandbox::combat::weaponInfo(id).hold;
                    hold.muzzle = sandbox::combat::weaponInfo(id).muzzle;
                    hold.aiming = aiming;
                    hold.hands = sandbox::combat::handHoldFrom(handPose, hands);
                    HumanoidPose pose;
                    sandbox::combat::applyWeaponHold(pose, hold, rig);
                    std::array<BoneTransform, BoneCount> core;
                    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), core);
                    std::array<BoneTransform, DetailCount> d;
                    detailTransforms(core, handPose, hands, d);
                    const bool left = hold.style == sandbox::combat::HoldStyle::Bow;
                    const glm::vec3 socket = gripSocket(d, left ? Side::Left : Side::Right, hands).position;
                    const glm::vec3 drawnAt = hold.hands.world(core[left ? ForeArmL : ForeArmR], left, rig.scale());
                    worst = std::max({worst, glm::length(socket - hold.gripModel), glm::length(drawnAt - socket)});
                }
            }
            char what[128];
            std::snprintf(what, sizeof what, "pistol, rifle, bat, bow held in the middle of the hand, hands x%.2f (m off)", handSize);
            check(worst < 0.01f, what, worst);
        }
    }

    // --- First person: the sights come up to the eye ---
    // Raised with atEye, a pistol's, a rifle's and a launcher's sight lines run through his eye (FaceSim's eye, in the
    // head's space), still pointing along the aim, with the hand still on the grip; without it they sit where they did.
    {
        using sandbox::combat::WeaponId;
        const DetailRig hands = defaultDetailRig();
        float worstLine = 0.0f, worstHand = 0.0f, worstTurn = 0.0f, thirdPerson = 0.0f;
        for (const WeaponId id : {WeaponId::Pistol, WeaponId::Rifle, WeaponId::Shotgun, WeaponId::Rocket}) {
            for (const float pitch : {-0.4f, 0.0f, 0.35f}) {
                for (const bool atEye : {false, true}) {
                    const sandbox::motion::GripPair g = sandbox::motion::gripsForWeapon(int(id));
                    DetailPose handPose;
                    handPose.left = gripPose(g.left, Side::Left, hands);
                    handPose.right = gripPose(g.right, Side::Right, hands);
                    sandbox::combat::WeaponHold hold;
                    hold.style = sandbox::combat::weaponInfo(id).hold;
                    hold.muzzle = sandbox::combat::weaponInfo(id).muzzle;
                    hold.aiming = true;
                    hold.aimPitch = pitch;
                    hold.atEye = atEye;
                    hold.sight = sandbox::combat::sightLine(id);
                    hold.hands = sandbox::combat::handHoldFrom(handPose, hands);
                    HumanoidPose pose;
                    sandbox::combat::applyWeaponHold(pose, hold, rig);
                    std::array<BoneTransform, BoneCount> core;
                    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), core);
                    const glm::vec3 eye = core[Head].position + core[Head].rotation * (hold.eyeLocal * rig.scale());
                    const glm::vec3 up = hold.upModel, axis = hold.forwardModel, side = glm::normalize(glm::cross(up, axis));
                    const glm::vec3 sight = hold.gripModel + side * hold.sight.x + up * hold.sight.y + axis * hold.sight.z;
                    glm::vec3 off = eye - sight;
                    off -= axis * glm::dot(off, axis);
                    const glm::vec3 aim(0.0f, std::sin(pitch), std::cos(pitch));
                    const glm::vec3 drawnAt = hold.hands.world(core[ForeArmR], false, rig.scale());
                    if (atEye) {
                        worstLine = std::max(worstLine, glm::length(off));
                        worstHand = std::max(worstHand, glm::length(drawnAt - hold.gripModel));
                        worstTurn = std::max(worstTurn, glm::length(axis - aim));
                    } else {
                        thirdPerson = std::max(thirdPerson, glm::length(off));
                    }
                }
            }
        }
        check(worstLine < 0.015f, "first person: pistol, rifle, shotgun, launcher sights line up with his eye (m off the line)", worstLine);
        check(worstHand < 0.01f, "and his hand is still on the grip (m)", worstHand);
        check(worstTurn < 0.02f, "and they point along the aim", worstTurn);
        check(thirdPerson > 0.04f, "behind him they stay at the shoulder, off his eye (m)", thirdPerson);
    }

    // --- Raised guns: the fists close round their grips ---
    // Each hand's knuckle line (little finger's knuckle to the index's) runs the way its grip does: the shooting
    // hand's index up toward the slide or receiver, the pistol's support hand the same way round the shooting hand,
    // a long gun's support hand along the handguard toward the muzzle. (First person, 01-02: the forearms weren't
    // turned for it, and the support hand met the pistol side on, fingers standing up beside it.)
    {
        using sandbox::combat::WeaponId;
        const DetailRig hands = defaultDetailRig();
        float worstR = 1.0f, worstL = 1.0f, worstFore = 1.0f;
        for (const WeaponId id : {WeaponId::Pistol, WeaponId::Rifle, WeaponId::Shotgun}) {
            for (const float pitch : {-0.4f, 0.0f, 0.35f}) {
                for (const bool atEye : {false, true}) {
                    const sandbox::motion::GripPair g = sandbox::motion::gripsForWeapon(int(id));
                    DetailPose handPose;
                    handPose.left = gripPose(g.left, Side::Left, hands);
                    handPose.right = gripPose(g.right, Side::Right, hands);
                    sandbox::combat::WeaponHold hold;
                    hold.style = sandbox::combat::weaponInfo(id).hold;
                    hold.muzzle = sandbox::combat::weaponInfo(id).muzzle;
                    hold.aiming = true;
                    hold.aimPitch = pitch;
                    hold.atEye = atEye;
                    hold.sight = sandbox::combat::sightLine(id);
                    hold.hands = sandbox::combat::handHoldFrom(handPose, hands);
                    HumanoidPose pose;
                    sandbox::combat::applyWeaponHold(pose, hold, rig);
                    std::array<BoneTransform, BoneCount> core;
                    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), core);
                    std::array<BoneTransform, DetailCount> d;
                    detailTransforms(core, handPose, hands, d);
                    const glm::vec3 kr = glm::normalize(d[IndexR1].position - d[PinkyR1].position);
                    const glm::vec3 kl = glm::normalize(d[IndexL1].position - d[PinkyL1].position);
                    const bool pistol = hold.style == sandbox::combat::HoldStyle::Pistol;
                    worstR = std::min(worstR, glm::dot(kr, hold.upModel));
                    (pistol ? worstL : worstFore) = std::min(pistol ? worstL : worstFore, glm::dot(kl, pistol ? hold.upModel : hold.forwardModel));
                    if (std::getenv("ANIM_DEBUG"))
                        std::printf("    %d pitch %.2f eye %d: right %.2f left %.2f\n", int(id), pitch, int(atEye),
                                    glm::dot(kr, hold.upModel), glm::dot(kl, pistol ? hold.upModel : hold.forwardModel));
                }
            }
        }
        check(worstR > 0.7f, "raised guns: the shooting hand's knuckles run up the grip (cos)", worstR);
        check(worstL > 0.75f, "and the pistol's support hand's round the shooting hand (cos)", worstL);
        // (The forearm turns only so far: the handguard hand gets most of the way, from across it (cos -0.4) before.)
        check(worstFore > 0.05f, "a long gun's support hand along the handguard, not across it (cos)", worstFore);
    }

    return g_failures ? 1 : 0;
}
