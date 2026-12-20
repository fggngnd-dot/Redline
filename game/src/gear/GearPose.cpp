#include "gear/GearPose.h"

#include <redline/anim/PoseBlend.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::gear {

using namespace redline::physics;
using redline::anim::Side;

HoldPose holdPoseFor(GearId id)
{
    switch (id) {
    case GearId::Binoculars:
    case GearId::Camera:
        return HoldPose::Eyes;
    case GearId::Flashlight:
        return HoldPose::Point;
    case GearId::MetalDetector:
        return HoldPose::Sweep;
    case GearId::FishingRod:
        return HoldPose::Rod;
    case GearId::CutOffTool:
    case GearId::Laptop:
    case GearId::FirstAid:
    case GearId::ThermalDrill:
        return HoldPose::TwoHand;
    case GearId::SnapGun:
    case GearId::KeyCloner:
    case GearId::LockPicks:
    case GearId::Lighter:
    case GearId::GlassCutter:
    case GearId::ZipTies:
    case GearId::GpsTracker:
    case GearId::Drone:
    case GearId::SlimJim:
        return HoldPose::Small;
    case GearId::PryBar:
    case GearId::BoltCutters:
    case GearId::JerryCan:
    case GearId::Grapple:
        return HoldPose::Carry;
    default:
        return HoldPose::None;
    }
}

namespace {

float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback)
{
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : fallback;
}

// Where the palm is (the middle of the closed hand) on a posed forearm (which includes the hand).
constexpr float kPalm = 0.36f;

} // namespace

void applyGearHold(HumanoidPose& pose, GearHold& hold, const HumanoidRig& rig, const glm::vec3& feet, const glm::quat& facing)
{
    hold.posed = false;
    if (hold.pose == HoldPose::None)
        return;
    const float s = rig.scale();
    const glm::vec3 f = facing * glm::vec3(0, 0, 1), l = facing * glm::vec3(1, 0, 0), u(0, 1, 0);
    const glm::quat inv = glm::inverse(facing);
    const float r = smooth(hold.raise);
    // Where the camera looks (pitch), as a direction.
    const float pitch = std::clamp(hold.aimPitch, -1.2f, 1.2f);
    const glm::vec3 look = f * std::cos(pitch) + u * std::sin(pitch);

    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    const glm::vec3 head = world[Head].position, chest = world[Chest].position, pelvis = world[Pelvis].position;
    const glm::vec3 shR = world[UpperArmR].position, shL = world[UpperArmL].position;
    const glm::vec3 eyes = head + u * (0.12f * s) + f * (0.085f * s);
    const redline::anim::DetailRig detail = redline::anim::defaultDetailRig().scaled(s);

    glm::vec3 grip{0.0f}, fwd = f, up = u;
    glm::vec3 left{0.0f};
    bool twoHands = false;
    float headDown = 0.0f;
    switch (hold.pose) {
    case HoldPose::Eyes: {
        // Low: held in front of the stomach, both hands; up: at the eyes along the view.
        const glm::vec3 low = chest - u * (0.22f * s) + f * (0.3f * s) - l * (0.04f * s);
        const glm::vec3 lookUp = safeNormalize(u - look * glm::dot(u, look), u);
        const glm::vec3 lookLeft = glm::cross(lookUp, look);
        const glm::vec3 high = eyes - lookLeft * (0.034f * s) + look * (0.085f * s) - lookUp * (0.01f * s);
        grip = glm::mix(low, high, r);
        fwd = safeNormalize(glm::mix(safeNormalize(f - u * 0.5f, f), look, r), f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        left = grip + glm::cross(up, fwd) * (0.068f * s);
        twoHands = true;
        headDown = 0.25f * (1.0f - r);
        break;
    }
    case HoldPose::Point: {
        const glm::vec3 low = pelvis + u * (0.12f * s) + f * (0.3f * s) - l * (0.2f * s);
        const glm::vec3 high = shR + look * (0.52f * s) + l * (0.1f * s) - u * (0.02f * s);
        grip = glm::mix(low, high, r);
        fwd = safeNormalize(glm::mix(safeNormalize(f - u * 0.55f, f), look, r), f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        if (r > 0.5f) { // the support hand under the torch hand (a cross-wrist hold)
            left = grip - up * (0.05f * s) - fwd * (0.04f * s) + l * (0.03f * s);
            twoHands = true;
        }
        break;
    }
    case HoldPose::Carry: {
        // Hanging at his right side, the tool pointing down and a little forward.
        const float swing = std::sin(hold.time * 4.2f) * 0.04f * s;
        grip = pelvis - l * (0.24f * s) + f * (0.05f * s + swing) - u * (0.02f * s);
        fwd = safeNormalize(f * 0.35f - u, -u);
        up = safeNormalize(f - fwd * glm::dot(f, fwd), f);
        break;
    }
    case HoldPose::Small: {
        grip = chest - u * (0.2f * s) + f * (0.3f * s) - l * (0.06f * s);
        fwd = safeNormalize(f * 0.85f - u * 0.15f + l * 0.25f, f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        headDown = 0.35f;
        break;
    }
    case HoldPose::Sweep: {
        // Arm in the cuff, the coil a hand's width off the ground and swung through ~50 degrees
        // each way, a full sweep every couple of seconds (how detectorists are taught to sweep).
        const float yaw = std::sin(hold.time * 2.6f) * 0.42f;
        const glm::vec3 dir = f * std::cos(yaw) - l * std::sin(yaw);
        grip = shR - u * (0.34f * s) + f * (0.26f * s) + l * (0.02f * s);
        fwd = safeNormalize(dir - u * 0.18f, f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        headDown = 0.4f;
        break;
    }
    case HoldPose::Rod: {
        grip = chest - u * (0.1f * s) + f * (0.32f * s) - l * (0.1f * s);
        fwd = safeNormalize(f + u * 0.55f, f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        left = grip - fwd * (0.3f * s) + l * (0.05f * s);
        twoHands = true;
        break;
    }
    case HoldPose::TwoHand: {
        const float jig = hold.work >= 0.0f ? std::sin(hold.time * 9.0f) * 0.01f * s : 0.0f;
        grip = chest - u * (0.14f * s - jig) + f * (0.36f * s) - l * (0.08f * s);
        fwd = safeNormalize(f - u * 0.2f, f);
        up = safeNormalize(u - fwd * glm::dot(u, fwd), u);
        left = grip + fwd * (0.1f * s) + l * (0.1f * s) + up * (0.02f * s);
        twoHands = true;
        headDown = 0.3f;
        break;
    }
    case HoldPose::None:
        return;
    }

    if (headDown > 0.0f)
        pose.local[Head] = pose.local[Head] * glm::angleAxis(headDown * 0.6f, glm::vec3(1, 0, 0));
    // The wrist sits a hand's length behind the palm, back along the forearm toward the elbow.
    // (the solver places the wrist), so aim the wrist that far short of where the palm should be.
    auto wristFor = [&](const glm::vec3& palm, const glm::vec3& shoulder, const glm::vec3& out) {
        const glm::vec3 elbow = shoulder - u * (0.27f * s) + out * (0.08f * s);
        return palm - safeNormalize(palm - elbow, f) * (0.075f * s);
    };
    const glm::vec3 elbowOutR = -l * 0.45f - u * 0.6f;
    redline::anim::solveArmIK(rig, pose, feet, facing, Side::Right, wristFor(grip, shR, -l), shR + elbowOutR, 1.0f, detail);
    if (twoHands)
        redline::anim::solveArmIK(rig, pose, feet, facing, Side::Left, wristFor(left, shL, l), shL + l * 0.45f - u * 0.6f, 1.0f,
                                  detail);

    // Where the palm really ended up (the solver may fall a little short): draw the tool there.
    rig.poseToWorld(pose, feet, facing, world);
    const BoneTransform& fore = world[ForeArmR];
    const glm::vec3 palm = fore.position + fore.rotation * glm::vec3(0.0f, -kPalm * s, 0.0f);
    hold.gripModel = inv * (palm - feet);
    hold.forwardModel = inv * fwd;
    hold.upModel = inv * up;
    hold.posed = true;
}

} // namespace sandbox::gear
