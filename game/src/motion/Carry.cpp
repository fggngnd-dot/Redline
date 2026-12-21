#include "motion/Carry.h"

#include <redline/anim/PoseBlend.h>

#include <algorithm>
#include <cmath>

namespace sandbox::motion {

using namespace redline::physics;

namespace {
glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

float heaviness(float kg) { return std::clamp(kg / 80.0f, 0.3f, 1.4f); }

// The hands, in the chest's frame (model +X his left), scaled by his size.
const glm::vec3 kGripLeft(0.16f, 0.03f, 0.25f), kGripRight(-0.16f, 0.03f, 0.25f);
const glm::vec3 kElbowLeft(0.42f, -0.18f, 0.02f), kElbowRight(-0.42f, -0.18f, 0.02f);
} // namespace

void ShoulderCarry::step(float dt, float speed, float phase, float turn, float accel, float kg)
{
    // Two pendulums about his neck (a carcass ~1.5 m long, its weight low on both
    // sides): rocked fore and aft by each footfall and by speeding up or slowing,
    // side to side as he turns. Heavier swings slower and less.
    const float h = heaviness(kg);
    const float k = 34.0f / h, damp = 3.4f;
    const float stride = speed > 0.2f ? std::min(speed, 2.2f) : 0.0f;
    const glm::vec2 push(std::sin(phase * 2.0f) * 1.6f * stride - accel * 0.35f, turn * 1.1f + std::sin(phase) * 0.9f * stride);
    swayVel += (-k * sway - damp * swayVel + push) * dt;
    sway = glm::clamp(sway + swayVel * dt, glm::vec2(-0.25f), glm::vec2(0.25f));
    // The load sags onto his shoulders as each foot lands and lifts as he rises.
    const float land = stride > 0.0f ? std::max(0.0f, -std::cos(phase * 2.0f)) * 0.9f * stride : 0.0f;
    bounceVel += (-160.0f * bounce - 14.0f * bounceVel - land) * dt;
    bounce = std::clamp(bounce + bounceVel * dt, -0.04f, 0.03f);
}

void shoulderCarryPose(HumanoidPose& p, const HumanoidRig& rig, const glm::vec3& feet, const glm::quat& facing,
                       const ShoulderCarry& c, float kg, float w)
{
    if (w <= 0.0f)
        return;
    const float h = heaviness(kg), s = rig.scale();
    // Bent into the load, head up to see where he's going.
    const float lean = (0.13f + 0.06f * h) * w;
    p.local[Spine] = p.local[Spine] * rotX(lean * 0.6f + c.sway.x * 0.12f * w) * rotZ(-c.sway.y * 0.10f * w);
    p.local[Chest] = p.local[Chest] * rotX(lean * 0.4f);
    p.local[Head] = p.local[Head] * rotX(-lean * 0.8f);
    // Knees softer under the weight.
    p.pelvisOffset.y -= 0.025f * s * h * w;
    for (int t : {ThighL, ThighR})
        p.local[size_t(t)] = p.local[size_t(t)] * rotX(-0.07f * h * w);
    for (int sh : {ShinL, ShinR})
        p.local[size_t(sh)] = p.local[size_t(sh)] * rotX(0.13f * h * w);
    for (int f : {FootL, FootR})
        p.local[size_t(f)] = p.local[size_t(f)] * rotX(-0.06f * h * w);
    if (c.lift < 1.0f) {
        // Heaving it up: down into a squat, back flat, then a drive up through the legs.
        const float dip = std::sin(3.14159265f * std::clamp(c.lift, 0.0f, 1.0f) * 0.5f + 3.14159265f * 0.5f) * w; // 1 -> 0
        const float hip = rig.restJoint(Pelvis).y;
        p.pelvisOffset.y -= hip * 0.38f * dip;
        p.pelvisOffset.z -= hip * 0.10f * dip;
        p.local[Pelvis] = p.local[Pelvis] * rotX(0.35f * dip);
        p.local[Spine] = p.local[Spine] * rotX(0.15f * dip);
        for (int t : {ThighL, ThighR})
            p.local[size_t(t)] = p.local[size_t(t)] * rotX(-1.25f * dip);
        for (int sh : {ShinL, ShinR})
            p.local[size_t(sh)] = p.local[size_t(sh)] * rotX(1.55f * dip);
        for (int f : {FootL, FootR})
            p.local[size_t(f)] = p.local[size_t(f)] * rotX(-0.35f * dip);
    }

    // Both hands up at the chest, on the legs.
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(p, feet, facing, world);
    const glm::vec3 chest = world[Chest].position;
    const glm::quat cr = world[Chest].rotation;
    namespace A = redline::anim;
    A::solveArmIK(rig, p, feet, facing, A::Side::Left, chest + cr * (kGripLeft * s), chest + cr * (kElbowLeft * s), w);
    A::solveArmIK(rig, p, feet, facing, A::Side::Right, chest + cr * (kGripRight * s), chest + cr * (kElbowRight * s), w);
}

CarryFrame shoulderCarryFrame(const std::array<BoneTransform, BoneCount>& bones, const HumanoidRig& rig,
                              const ShoulderCarry& c)
{
    const float s = rig.scale();
    CarryFrame f;
    const glm::quat cr = bones[Chest].rotation;
    // The carcass keeps level-ish: half his chest's pitch, all of its turn.
    glm::vec3 fwd = cr * glm::vec3(0, 0, 1);
    fwd.y = 0.0f;
    const float yaw = glm::length(fwd) > 1e-4f ? std::atan2(fwd.x, fwd.z) : 0.0f;
    const glm::quat level = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    f.facing = glm::normalize(glm::slerp(level, cr, 0.5f));
    // (the head bone starts at the top of the neck)
    f.shoulders = bones[Head].position + cr * (glm::vec3(0.0f, -0.07f, -0.07f) * s) + glm::vec3(0.0f, c.bounce, 0.0f);
    f.gripFront = bones[ForeArmL].position + bones[ForeArmL].rotation * glm::vec3(0.0f, -rig.boneLength(ForeArmL), 0.0f);
    f.gripHind = bones[ForeArmR].position + bones[ForeArmR].rotation * glm::vec3(0.0f, -rig.boneLength(ForeArmR), 0.0f);
    f.sway = c.sway;
    f.bounce = c.bounce;
    return f;
}

} // namespace sandbox::motion
