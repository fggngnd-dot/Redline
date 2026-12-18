#include "GetUp.h"

#include "Motion.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::motion {

using namespace redline::physics;
using redline::anim::MotionClip;

namespace {

glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float angleBetween(const glm::quat& a, const glm::quat& b)
{
    return 2.0f * std::acos(std::clamp(std::abs(glm::dot(a, b)), 0.0f, 1.0f));
}

} // namespace

bool planGetUp(const std::array<BoneTransform, BoneCount>& lying, const HumanoidRig& rig, float groundY,
               uint32_t seed, GetUp& out)
{
    static const char* kClips[] = {"getup_back",  "getup_back_b",  "getup_back_c", "getup_front",
                                   "getup_front_b", "getup_front_c", "getup_side",   "getup_side_b"};
    const glm::quat lie = glm::normalize(lying[Pelvis].rotation);
    struct Option {
        const MotionClip* clip;
        float yaw, mismatch;
    };
    Option best{nullptr, 0.0f, 10.0f};
    Option options[8];
    int count = 0;
    for (const char* name : kClips) {
        const MotionClip* c = clip(name);
        if (!c || c->frames.empty())
            continue;
        const glm::quat start = c->frames.front().local[Pelvis];
        // The turn that lines the clip's first frame up with the body (only its yaw is usable).
        const glm::vec3 f = (lie * glm::inverse(start)) * glm::vec3(0, 0, 1);
        const float yaw = std::atan2(f.x, f.z);
        const float mismatch = angleBetween(rotY(yaw) * start, lie);
        options[count++] = {c, yaw, mismatch};
        if (mismatch < best.mismatch)
            best = {c, yaw, mismatch};
    }
    if (!best.clip)
        return false;
    // A little variety among the ones that fit nearly as well.
    int close = 0;
    for (int i = 0; i < count; ++i)
        if (options[i].mismatch < best.mismatch + 0.2f)
            ++close;
    int pickIndex = int(seed % uint32_t(std::max(close, 1)));
    for (int i = 0; i < count; ++i)
        if (options[i].mismatch < best.mismatch + 0.2f && pickIndex-- == 0) {
            best = options[i];
            break;
        }

    out.clip = best.clip;
    out.yaw = best.yaw;
    out.time = 0.0f;
    const MotionClip::Frame& first = best.clip->frames.front();
    const glm::vec3 pelvisInClip = rig.restJoint(Pelvis) + first.pelvis * rig.scale();
    out.feet = lying[Pelvis].position - rotY(best.yaw) * pelvisInClip;
    out.feet.y = groundY;
    rig.worldToPose(lying, out.from);
    out.fromPelvis = lying[Pelvis].position;
    return true;
}

bool stepGetUp(GetUp& g, const HumanoidRig& rig, const HumanoidPose& stand, float dt,
               std::array<BoneTransform, BoneCount>& bones)
{
    if (!g.clip)
        return true;
    g.time += dt;
    const float t = std::min(g.time, g.duration());
    HumanoidPose pose;
    g.clip->sample(t * g.rate, pose, rig.scale());
    // Settle into the standing pose over the last moment.
    const float settle = smooth01((t - (g.duration() - 0.3f)) / 0.3f);
    if (settle > 0.0f)
        for (int b = 1; b < BoneCount; ++b)
            pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], stand.local[size_t(b)], settle);

    const glm::quat facing = rotY(g.yaw);
    std::array<BoneTransform, BoneCount> clipBones;
    rig.poseToWorld(pose, g.feet, facing, clipBones);

    // Blend in from how the ragdoll lay.
    const float w = smooth01(g.time / 0.4f);
    const glm::quat pelvisRot = glm::normalize(glm::slerp(g.from.local[Pelvis], clipBones[Pelvis].rotation, w));
    const glm::vec3 pelvisPos = glm::mix(g.fromPelvis, clipBones[Pelvis].position, w);
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        if (parent < 0) {
            bones[size_t(b)] = {pelvisPos, pelvisRot};
            continue;
        }
        const glm::quat local = glm::slerp(g.from.local[size_t(b)], pose.local[size_t(b)], w);
        const BoneTransform& p = bones[size_t(parent)];
        bones[size_t(b)].position = p.position + p.rotation * rig.restOffset(b);
        bones[size_t(b)].rotation = glm::normalize(p.rotation * local);
    }
    return g.time >= g.duration();
}

} // namespace sandbox::motion
