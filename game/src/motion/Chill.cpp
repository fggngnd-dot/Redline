#include "motion/Chill.h"

#include "motion/Activities.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/anim/PoseBlend.h>

namespace sandbox::motion {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
// How far he'll look (and stroll over) for a wall to lean on, or a railing.
constexpr float kWallReach = 2.6f, kRailReach = 2.2f;
glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

// Which leg takes his weight (+1 left, -1 right), easing over ~1.5 s every
// 12-20 s as he shifts from one to the other.
float weightSide(float t, uint32_t seed)
{
    const float period = 24.0f + float(seed % 9u);
    const float phase = float(seed % 97u) * 0.37f;
    return std::tanh(4.0f * std::sin(2.0f * kPi * t / period + phase));
}

// Standing easy: weight on one leg, the other knee soft, hips dropped toward
// it, the spine leaning back over the standing leg; breathing in the chest.
void standEasy(HumanoidPose& p, float t, uint32_t seed, float scale, float amount = 1.0f)
{
    const float w = weightSide(t, seed) * amount; // +: on the left leg
    p.pelvisOffset.x += 0.035f * scale * w;
    p.pelvisOffset.y -= 0.012f * scale * std::abs(w);
    p.local[Pelvis] = p.local[Pelvis] * rotZ(-0.05f * w);
    p.local[Spine] = p.local[Spine] * rotZ(0.035f * w);
    p.local[Chest] = p.local[Chest] * rotZ(0.02f * w);
    // The standing leg comes in under the hips, the other relaxes.
    const float l = std::max(0.0f, -w), r = std::max(0.0f, w); // relaxed amount
    p.local[ThighL] = p.local[ThighL] * rotZ(0.05f * w) * rotX(-0.10f * l) * rotY(0.12f * l);
    p.local[ShinL] = p.local[ShinL] * rotX(0.24f * l);
    p.local[FootL] = p.local[FootL] * rotX(-0.10f * l);
    p.local[ThighR] = p.local[ThighR] * rotZ(0.05f * w) * rotX(-0.10f * r) * rotY(-0.12f * r);
    p.local[ShinR] = p.local[ShinR] * rotX(0.24f * r);
    p.local[FootR] = p.local[FootR] * rotX(-0.10f * r);
    // Slow breathing (about 14 a minute) and a little sway.
    const float breath = std::sin(t * 1.47f);
    p.local[Chest] = p.local[Chest] * rotX(-0.012f * breath);
    p.local[Spine] = p.local[Spine] * rotX(0.006f * std::sin(t * 0.31f + 1.0f));
    p.local[Head] = p.local[Head] * rotX(0.01f * breath) * rotY(0.08f * std::sin(t * 0.17f + float(seed % 13u)));
}

// Arms folded across the chest (left forearm over the right), by IK from the chest.
void foldArms(HumanoidPose& p, const HumanoidRig& rig, const glm::vec3& feet, const glm::quat& facing, float t)
{
    std::array<BoneTransform, BoneCount> w;
    rig.poseToWorld(p, feet, facing, w);
    const float s = rig.scale();
    const glm::vec3 chest = w[Chest].position;
    const glm::quat cr = w[Chest].rotation;
    const float breath = 0.006f * s * std::sin(t * 1.47f);
    const glm::vec3 overL = chest + cr * (glm::vec3(-0.09f, 0.05f, 0.21f) * s) + cr * glm::vec3(0, breath, breath);
    const glm::vec3 underR = chest + cr * (glm::vec3(0.10f, 0.0f, 0.19f) * s) + cr * glm::vec3(0, breath, breath);
    namespace A = redline::anim;
    A::solveArmIK(rig, p, feet, facing, A::Side::Left, overL, chest + cr * (glm::vec3(0.38f, -0.16f, 0.12f) * s), 1.0f);
    A::solveArmIK(rig, p, feet, facing, A::Side::Right, underR, chest + cr * (glm::vec3(-0.38f, -0.2f, 0.1f) * s), 1.0f);
}

} // namespace

const char* chillName(Chill c)
{
    switch (c) {
    case Chill::ArmsFolded: return "arms folded";
    case Chill::LeanWall: return "leaning on a wall";
    case Chill::LeanRail: return "on a railing";
    case Chill::SitGround: return "sitting with the phone";
    default: return "none";
    }
}

ChillSpot findChillSpot(const PhysicsWorld& world, const glm::vec3& feet, float yaw, const HumanoidRig& rig, bool canSit,
                        uint32_t seed)
{
    const float s = rig.scale();
    ChillSpot spot;
    spot.feet = feet;
    spot.yaw = yaw;
    float bestWall = 1e9f, bestRail = 1e9f;
    ChillSpot wall, rail;
    for (int k = 0; k < 16; ++k) {
        const float a = yaw + float(k) * (2.0f * kPi / 16.0f);
        const glm::vec3 dir(std::sin(a), 0.0f, std::cos(a));
        auto ray = [&](float h, float reach) { return world.castRay(feet + glm::vec3(0, h, 0), feet + glm::vec3(0, h, 0) + dir * reach); };
        // A wall or pillar: solid from the hips to above the head, and upright.
        const RayHit mid = ray(1.2f * s, kWallReach);
        if (mid.hit && std::abs(mid.normal.y) < 0.3f) {
            const RayHit low = ray(0.5f * s, kWallReach + 0.2f), high = ray(1.75f * s, kWallReach + 0.2f);
            const float d = mid.fraction * kWallReach;
            if (low.hit && high.hit && std::abs(low.fraction * (kWallReach + 0.2f) - d) < 0.15f &&
                std::abs(high.fraction * (kWallReach + 0.2f) - d) < 0.2f &&
                d < bestWall) {
                const glm::vec3 n = glm::normalize(glm::vec3(mid.normal.x, 0.0f, mid.normal.z));
                // Is there room to stand 0.3 m out from it?
                const glm::vec3 at = glm::vec3(mid.point.x, feet.y, mid.point.z) + n * (0.30f * s);
                const RayHit floor = world.castRay(at + glm::vec3(0, 0.6f, 0), at - glm::vec3(0, 0.6f, 0));
                if (floor.hit && std::abs(floor.point.y - feet.y) < 0.15f) {
                    bestWall = d;
                    wall.pose = Chill::LeanWall;
                    wall.feet = glm::vec3(at.x, floor.point.y, at.z);
                    wall.yaw = std::atan2(n.x, n.z); // his back to it
                }
            }
        }
        // A railing (or a ledge) at waist height: hit at 0.8 m, clear above 1.35 m.
        const RayHit waist = ray(0.8f * s, kRailReach);
        if (waist.hit && std::abs(waist.normal.y) < 0.5f && !ray(1.35f * s, kRailReach + 0.3f).hit) {
            const float d = waist.fraction * kRailReach;
            const glm::vec3 inside = waist.point + dir * 0.06f;
            const RayHit top = world.castRay(inside + glm::vec3(0, 0.6f, 0), inside - glm::vec3(0, 0.6f, 0));
            const float h = top.hit ? top.point.y - feet.y : -1.0f;
            if (h > 0.85f * s && h < 1.2f * s && d < bestRail) {
                bestRail = d;
                rail.pose = Chill::LeanRail;
                rail.railHeight = h;
                const glm::vec3 n = glm::normalize(glm::vec3(-dir.x, 0.0f, -dir.z));
                const glm::vec3 at = glm::vec3(waist.point.x, feet.y, waist.point.z) + n * (0.42f * s);
                rail.feet = at;
                rail.yaw = std::atan2(dir.x, dir.z); // facing it
            }
        }
    }
    const bool both = wall.pose != Chill::None && rail.pose != Chill::None;
    if (both)
        return (seed & 1u) ? wall : rail;
    if (wall.pose != Chill::None)
        return wall;
    if (rail.pose != Chill::None)
        return rail;
    spot.pose = canSit && (seed % 3u) == 0u ? Chill::SitGround : Chill::ArmsFolded;
    return spot;
}

HumanoidPose chillPose(const ChillSpot& spot, float time, uint32_t seed, const HumanoidRig& rig, const glm::vec3& feet,
                       const glm::quat& facing)
{
    const float s = rig.scale();
    HumanoidPose p;
    switch (spot.pose) {
    case Chill::SitGround: {
        if (!activityPose(Activity::SitGround, time, seed, p))
            break;
        layerActivity(Activity::PhoneText, time, seed, p, 1.0f);
        sitAt(Activity::SitGround, seed, 0.0f, s, p);
        return p;
    }
    case Chill::LeanWall: {
        // His body one straight line from the feet, tipped back until his
        // shoulder blades meet the wall 0.3 m behind his heels.
        const float a = 0.15f;
        const float hip = rig.restJoint(Pelvis).y;
        p.local[Pelvis] = rotX(-a);
        p.pelvisOffset = glm::vec3(0.0f, -hip * (1.0f - std::cos(a)), -hip * std::sin(a));
        standEasy(p, time, seed, s, 0.5f);
        // One foot flat up against the wall behind him, now and then.
        const float up = std::clamp(std::sin(time * 0.11f + float(seed % 7u)) * 3.0f, 0.0f, 1.0f);
        const int thigh = (seed & 2u) ? ThighL : ThighR, shin = thigh + 1, foot = thigh + 2;
        p.local[size_t(thigh)] = p.local[size_t(thigh)] * rotX(-0.55f * up);
        p.local[size_t(shin)] = p.local[size_t(shin)] * rotX(1.35f * up);
        p.local[size_t(foot)] = p.local[size_t(foot)] * rotX(0.35f * up);
        p.local[Head] = p.local[Head] * rotX(0.10f); // chin level again
        foldArms(p, rig, feet, facing, time);
        return p;
    }
    case Chill::LeanRail: {
        // Forearms on the rail, leaning on them, hips back, one ankle crossed.
        p.local[Spine] = rotX(0.30f);
        p.local[Chest] = rotX(0.28f);
        p.local[Head] = rotX(-0.35f);
        p.pelvisOffset = glm::vec3(0.0f, -0.01f * s, -0.07f * s);
        p.local[Pelvis] = rotX(0.12f);
        p.local[ThighL] = rotX(-0.12f);
        p.local[ThighR] = rotX(-0.12f);
        const int cross = (seed & 1u) ? ThighL : ThighR;
        const float side = cross == ThighL ? -1.0f : 1.0f;
        p.local[size_t(cross)] = p.local[size_t(cross)] * rotZ(0.12f * side) * rotX(0.05f);
        p.local[size_t(cross + 1)] = rotX(0.30f);
        p.local[size_t(cross + 2)] = rotX(0.55f); // on its toes
        const float breath = std::sin(time * 1.47f);
        p.local[Chest] = p.local[Chest] * rotX(-0.01f * breath);
        p.local[Head] = p.local[Head] * rotY(0.25f * std::sin(time * 0.13f + float(seed % 11u))); // looking about
        std::array<BoneTransform, BoneCount> w;
        rig.poseToWorld(p, feet, facing, w);
        const glm::vec3 fwd = facing * glm::vec3(0, 0, 1), left = facing * glm::vec3(1, 0, 0);
        const glm::vec3 railAt = feet + fwd * (0.42f * s) + glm::vec3(0, spot.railHeight + 0.05f * s, 0);
        namespace A = redline::anim;
        A::solveArmIK(rig, p, feet, facing, A::Side::Left, railAt + left * (0.12f * s) + fwd * 0.02f,
                      railAt + left * (0.35f * s) - fwd * (0.15f * s), 1.0f);
        A::solveArmIK(rig, p, feet, facing, A::Side::Right, railAt - left * (0.12f * s) + fwd * 0.02f,
                      railAt - left * (0.35f * s) - fwd * (0.15f * s), 1.0f);
        return p;
    }
    case Chill::ArmsFolded:
    default:
        standEasy(p, time, seed, s);
        foldArms(p, rig, feet, facing, time);
        return p;
    }
    standEasy(p, time, seed, s);
    return p;
}

} // namespace sandbox::motion
