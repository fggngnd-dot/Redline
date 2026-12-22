#include "motion/ClimbAboard.h"

#include <redline/anim/PoseBlend.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::motion {

using namespace redline::physics;

namespace {

float smooth01(float a, float b, float x)
{
    const float t = std::clamp((x - a) / std::max(b - a, 1e-4f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::quat rx(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rz(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

// The key poses, in order.
HumanoidPose treading()
{
    HumanoidPose p;
    p.local[UpperArmL] = rz(0.9f) * rx(-0.3f);
    p.local[UpperArmR] = rz(-0.9f) * rx(-0.3f);
    p.local[ForeArmL] = rx(-0.5f);
    p.local[ForeArmR] = rx(-0.5f);
    p.local[ThighL] = rx(-0.5f);
    p.local[ThighR] = rx(-0.3f);
    p.local[ShinL] = rx(1.0f);
    p.local[ShinR] = rx(0.8f);
    return p;
}

HumanoidPose hanging()
{
    // Arms straight up to the rail, a little apart; legs hanging, knees soft; head tipped back.
    HumanoidPose p;
    p.local[UpperArmL] = rx(-2.95f) * rz(0.15f);
    p.local[UpperArmR] = rx(-2.95f) * rz(-0.15f);
    p.local[ForeArmL] = rx(-0.15f);
    p.local[ForeArmR] = rx(-0.15f);
    p.local[ThighL] = rx(-0.15f);
    p.local[ThighR] = rx(-0.05f);
    p.local[ShinL] = rx(0.3f);
    p.local[ShinR] = rx(0.2f);
    p.local[Head] = rx(-0.25f);
    return p;
}

HumanoidPose chestOver()
{
    // Pressed up: hands on the rail by the hips, elbows bent back, the chest leaning in over the gunwale.
    HumanoidPose p;
    p.local[Spine] = rx(0.35f);
    p.local[Chest] = rx(0.3f);
    p.local[UpperArmL] = rx(0.35f) * rz(0.25f);
    p.local[UpperArmR] = rx(0.35f) * rz(-0.25f);
    p.local[ForeArmL] = rx(-1.3f);
    p.local[ForeArmR] = rx(-1.3f);
    p.local[ThighL] = rx(-0.2f);
    p.local[ThighR] = rx(-0.3f);
    p.local[ShinL] = rx(0.4f);
    p.local[ShinR] = rx(0.5f);
    p.local[Head] = rx(0.2f);
    return p;
}

HumanoidPose legOver()
{
    // The right leg swung up and over the rail, the body low across it.
    HumanoidPose p;
    p.local[Spine] = rx(0.55f);
    p.local[Chest] = rx(0.25f);
    p.local[UpperArmL] = rx(-0.4f) * rz(0.35f);
    p.local[UpperArmR] = rx(-0.2f) * rz(-0.3f);
    p.local[ForeArmL] = rx(-1.0f);
    p.local[ForeArmR] = rx(-1.1f);
    p.local[ThighR] = rx(-1.6f) * rz(-0.45f);
    p.local[ShinR] = rx(1.7f);
    p.local[ThighL] = rx(0.15f);
    p.local[ShinL] = rx(0.6f);
    return p;
}

HumanoidPose crouch()
{
    HumanoidPose p;
    p.local[Spine] = rx(0.35f);
    p.local[Chest] = rx(0.15f);
    p.local[ThighL] = rx(-1.55f);
    p.local[ThighR] = rx(-1.45f);
    p.local[ShinL] = rx(2.2f);
    p.local[ShinR] = rx(2.1f);
    p.local[FootL] = rx(-0.6f);
    p.local[FootR] = rx(-0.6f);
    p.local[UpperArmL] = rx(-0.6f) * rz(0.2f);
    p.local[UpperArmR] = rx(-0.6f) * rz(-0.2f);
    p.local[ForeArmL] = rx(-0.9f);
    p.local[ForeArmR] = rx(-0.9f);
    p.pelvisOffset = {0.0f, -0.42f, 0.05f};
    return p;
}

HumanoidPose mix(const HumanoidPose& a, const HumanoidPose& b, float s)
{
    HumanoidPose p;
    for (int i = 0; i < BoneCount; ++i)
        p.local[size_t(i)] = glm::slerp(a.local[size_t(i)], b.local[size_t(i)], s);
    p.pelvisOffset = a.pelvisOffset + (b.pelvisOffset - a.pelvisOffset) * s;
    return p;
}

} // namespace

void climbAboardPose(float t, const water::BoatGrip& g, const glm::mat4& deckToWorld, const HumanoidRig& rig, HumanoidPose& pose,
                     glm::vec3& feet, glm::quat& facing)
{
    const glm::vec3 grip = glm::vec3(deckToWorld * glm::vec4(g.point, 1.0f));
    const glm::vec3 stand = glm::vec3(deckToWorld * glm::vec4(g.standAt, 1.0f));
    glm::vec3 out = glm::vec3(deckToWorld * glm::vec4(g.normal, 0.0f));
    out.y = 0.0f;
    out = glm::length(out) > 1e-4f ? glm::normalize(out) : glm::vec3(1, 0, 0);
    // Facing the hull (into the boat).
    facing = glm::angleAxis(std::atan2(-out.x, -out.z), glm::vec3(0, 1, 0));
    const float s = rig.scale();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 along = glm::normalize(glm::cross(up, out)); // along the gunwale

    // Where the feet are at each beat. A low gunwale is half a pull; a high
    // one is a full hang from straight arms (the hang never goes deeper than
    // the water lets him float: head up, chin at the waterline).
    const float hang = std::min(1.65f * s, g.freeboard + 1.2f * s);
    const glm::vec3 inWater = grip + out * 0.45f - up * hang;                  // hands on the rail, arms straight up
    const glm::vec3 pulled = grip + out * 0.32f - up * (1.25f * s);           // chest at the rail
    const glm::vec3 astride = grip + out * 0.05f - up * (0.88f * s);          // leg over, hips at the rail
    const glm::vec3 onDeck = stand;

    // The beats (vvslov's reference): reach 0-0.2, hang to 1.0, pull 1.0-1.4,
    // chest over and a breath to 1.6, leg over 1.6-2.0, astride to 2.2, roll
    // in to a crouch 2.2-3.0, up by 3.2.
    if (t < 0.2f) {
        pose = mix(treading(), hanging(), smooth01(0.0f, 0.2f, t));
        feet = inWater + up * (0.25f * (1.0f - smooth01(0.0f, 0.2f, t)));
    } else if (t < 1.0f) {
        // Hanging: the legs kick lazily, the body sways with the hull.
        pose = hanging();
        const float kick = std::sin(t * 7.0f);
        pose.local[ThighL] = pose.local[ThighL] * rx(-0.15f * kick);
        pose.local[ThighR] = pose.local[ThighR] * rx(0.15f * kick);
        feet = inWater + up * (0.03f * std::sin(t * 9.0f));
    } else if (t < 1.4f) {
        const float u = smooth01(1.0f, 1.4f, t);
        pose = mix(hanging(), chestOver(), u);
        feet = glm::mix(inWater, pulled, u);
    } else if (t < 1.6f) {
        pose = chestOver();
        feet = pulled;
    } else if (t < 2.0f) {
        const float u = smooth01(1.6f, 2.0f, t);
        pose = mix(chestOver(), legOver(), u);
        feet = glm::mix(pulled, astride, u);
    } else if (t < 2.2f) {
        pose = legOver();
        feet = astride;
    } else if (t < 3.0f) {
        const float u = smooth01(2.2f, 3.0f, t);
        pose = mix(legOver(), crouch(), u);
        // Over the rail in an arc, then down onto the sole.
        feet = glm::mix(astride, onDeck, u) + up * (0.35f * std::sin(u * 3.14159f));
    } else {
        const float u = smooth01(3.0f, kClimbAboardTime, t);
        pose = mix(crouch(), HumanoidPose(), u);
        feet = onDeck;
    }

    // Hands stay on the gunwale (shoulder width apart) from the reach until
    // he's rolled in: the pose only says how the arms are bent, IK puts the
    // wrists on the rail as the hull moves under them. Pressing up, the
    // elbows point back out over the water; hanging, out to the sides.
    const float hands = smooth01(0.05f, 0.2f, t) * (1.0f - smooth01(2.3f, 2.7f, t));
    if (hands > 0.001f) {
        const float press = smooth01(1.0f, 1.4f, t);
        for (int side = 0; side < 2; ++side) {
            const float sgn = side == 0 ? 1.0f : -1.0f; // left hand at +along (he faces -out)
            const glm::vec3 wrist = grip + along * (sgn * 0.27f * s) + up * (0.05f * s) + out * (0.04f * s);
            const glm::vec3 hint = grip + along * (sgn * 0.6f * s) + out * (0.3f + 0.3f * press) - up * (0.2f * s + 0.4f * press);
            redline::anim::solveArmIK(rig, pose, feet, facing, side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right,
                                      wrist, hint, hands);
        }
    }
    // Rolled in: the soles find the deck as it rolls (crouch and stand).
    const float soles = smooth01(2.7f, 3.0f, t);
    if (soles > 0.001f) {
        for (int side = 0; side < 2; ++side) {
            const float sgn = side == 0 ? 1.0f : -1.0f;
            const glm::vec3 ankle = onDeck + along * (sgn * 0.13f * s) + up * rig.restJoint(FootL).y;
            redline::anim::solveLegIK(rig, pose, feet, facing, side == 0 ? redline::anim::Side::Left : redline::anim::Side::Right,
                                      ankle, ankle + glm::vec3(facing * glm::vec3(0, 0.5f, 1.0f)), soles);
        }
    }
}

} // namespace sandbox::motion
