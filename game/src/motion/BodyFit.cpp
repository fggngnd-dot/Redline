#include "motion/BodyFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::motion {

using namespace redline::physics;

namespace {

using Bones = std::array<BoneTransform, BoneCount>;

// How far a point (with this thickness) must move to leave the torso, and
// which way (world), at the slices bracketing its height. Zero when clear.
glm::vec3 pushOut(const glm::vec3& p, float radius, const HumanoidRig& rig, const Bones& w)
{
    const auto& slices = rig.torso();
    // The point in each slice's bone frame, and its height over the slice.
    std::array<glm::vec3, 4> q{};
    std::array<float, 4> dy{};
    for (size_t i = 0; i < slices.size(); ++i) {
        const BoneTransform& b = w[size_t(slices[i].bone)];
        q[i] = glm::inverse(b.rotation) * (p - b.position);
        dy[i] = q[i].y - slices[i].height;
    }
    // Below the hips or above the lower chest: the arm is free (thighs, shoulders).
    const float margin = 0.05f * rig.scale();
    if (dy[0] < -margin || dy[3] > margin)
        return glm::vec3(0.0f);
    size_t i = 0;
    while (i + 2 < slices.size() && dy[i + 1] > 0.0f)
        ++i;
    const float span = dy[i] - dy[i + 1];
    const float t = span > 1e-5f ? std::clamp(dy[i] / span, 0.0f, 1.0f) : 0.0f;
    const TorsoSection& a = slices[i];
    const TorsoSection& b = slices[i + 1];
    const glm::vec3 local = glm::mix(q[i], q[i + 1], t);
    // An arm may rest against the body (skin gives a little, as arms at the
    // sides do): only a deeper overlap than that counts.
    const float give = 0.016f * rig.scale();
    const float half = glm::mix(a.halfWidth, b.halfWidth, t) + radius - give;
    const float front = glm::mix(a.front, b.front, t) + radius - give;
    const float back = glm::mix(a.back, b.back, t) + radius - give;
    const float depth = local.z >= 0.0f ? front : back;
    const float ex = local.x / half, ez = local.z / depth;
    if (ex * ex + ez * ez >= 1.0f)
        return glm::vec3(0.0f);
    // Out sideways (an arm at the hip or waist) or forward/back (a hand over
    // the belly): whichever is the shorter way out.
    const float side = half * std::sqrt(std::max(0.0f, 1.0f - ez * ez)) - std::abs(local.x);
    const float fore = depth * std::sqrt(std::max(0.0f, 1.0f - ex * ex)) - std::abs(local.z);
    glm::vec3 push(0.0f);
    if (side <= fore)
        push.x = (local.x >= 0.0f ? 1.0f : -1.0f) * side;
    else
        push.z = (local.z >= 0.0f ? 1.0f : -1.0f) * fore;
    const glm::quat frame = glm::slerp(w[size_t(a.bone)].rotation, w[size_t(b.bone)].rotation, t);
    return frame * push;
}

struct ArmPoint {
    glm::vec3 at;
    float radius;
};

// The points along one arm that mustn't go through the body.
std::array<ArmPoint, 4> armPoints(const HumanoidRig& rig, const Bones& w, int side)
{
    const int upper = side == 0 ? UpperArmL : UpperArmR, fore = side == 0 ? ForeArmL : ForeArmR;
    const glm::vec3 shoulder = w[size_t(upper)].position, elbow = w[size_t(fore)].position;
    const float foreLen = std::max(rig.boneLength(fore) - 0.18f * rig.scale(), 0.1f); // to the wrist, not the fingers
    const glm::vec3 wrist = elbow + w[size_t(fore)].rotation * glm::vec3(0.0f, -foreLen, 0.0f);
    const float ru = rig.boneRadius(upper), rf = rig.boneRadius(fore);
    return {ArmPoint{glm::mix(shoulder, elbow, 0.6f), ru * 0.8f}, ArmPoint{elbow, ru * 0.85f},
            ArmPoint{glm::mix(elbow, wrist, 0.5f), rf * 0.9f}, ArmPoint{wrist, rf * 0.7f}};
}

} // namespace

float armInTorso(const HumanoidPose& pose, const HumanoidRig& rig, int side)
{
    Bones w;
    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
    float worst = 0.0f;
    for (const ArmPoint& p : armPoints(rig, w, side))
        worst = std::max(worst, glm::length(pushOut(p.at, p.radius, rig, w)));
    return worst;
}

bool fitPoseToBody(HumanoidPose& pose, const HumanoidRig& rig, float weight, bool arms)
{
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0f)
        return false;
    bool moved = false;
    Bones w;

    // --- Heavy thighs: stood apart, feet kept flat, the hips lowered to keep them on the ground ---
    const float spread = rig.thighSpread() * weight;
    if (spread > 1e-4f) {
        rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
        const glm::quat footL = w[FootL].rotation, footR = w[FootR].rotation;
        pose.local[ThighL] = glm::angleAxis(spread, glm::vec3(0, 0, 1)) * pose.local[ThighL];
        pose.local[ThighR] = glm::angleAxis(-spread, glm::vec3(0, 0, 1)) * pose.local[ThighR];
        pose.pelvisOffset.y -= rig.legLength() * (1.0f - std::cos(spread));
        rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
        pose.local[FootL] = glm::normalize(glm::inverse(w[ShinL].rotation) * footL);
        pose.local[FootR] = glm::normalize(glm::inverse(w[ShinR].rotation) * footR);
        moved = true;
    }

    // --- Arms: the least turn of the shoulder that takes every point out of the torso ---
    if (arms) {
        for (int side = 0; side < 2; ++side) {
            const int upper = side == 0 ? UpperArmL : UpperArmR;
            float turned = 0.0f;
            for (int pass = 0; pass < 4; ++pass) {
                rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
                const glm::vec3 shoulder = w[size_t(upper)].position;
                glm::quat best(1, 0, 0, 0);
                float bestAngle = 0.0f;
                for (const ArmPoint& p : armPoints(rig, w, side)) {
                    const glm::vec3 push = pushOut(p.at, p.radius, rig, w);
                    if (glm::dot(push, push) < 1e-8f)
                        continue;
                    const glm::vec3 from = p.at - shoulder, to = p.at + push * 1.05f - shoulder;
                    const float lf = glm::length(from), lt = glm::length(to);
                    if (lf < 1e-3f || lt < 1e-3f)
                        continue;
                    const float c = std::clamp(glm::dot(from, to) / (lf * lt), -1.0f, 1.0f);
                    const float angle = std::acos(c);
                    if (angle > bestAngle) {
                        bestAngle = angle;
                        const glm::vec3 axis = glm::cross(from, to);
                        if (glm::dot(axis, axis) > 1e-12f)
                            best = glm::angleAxis(angle, glm::normalize(axis));
                    }
                }
                if (bestAngle < 1e-4f)
                    break;
                // Never more than ~35 degrees in all: past that the clip wanted the arm there.
                const float allowed = std::min(bestAngle, std::max(0.0f, 0.6f - turned));
                if (allowed <= 0.0f)
                    break;
                const glm::quat step = glm::slerp(glm::quat(1, 0, 0, 0), best, (allowed / bestAngle) * weight);
                const glm::quat parent = w[Chest].rotation;
                pose.local[size_t(upper)] = glm::normalize(glm::inverse(parent) * step * parent * pose.local[size_t(upper)]);
                turned += allowed * weight;
                moved = true;
            }
        }
    }
    return moved;
}

} // namespace sandbox::motion
