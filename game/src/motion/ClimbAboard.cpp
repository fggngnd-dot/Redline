#include "motion/ClimbAboard.h"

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

    // Where the feet are at each beat.
    const glm::vec3 inWater = grip + out * 0.45f - glm::vec3(0.0f, 2.05f * s, 0.0f);     // hands at the rail, arms straight up
    const glm::vec3 pulled = grip + out * 0.32f - glm::vec3(0.0f, 1.25f * s, 0.0f);      // chest at the rail
    const glm::vec3 astride = grip + out * 0.05f - glm::vec3(0.0f, 0.75f * s, 0.0f);     // leg over, hips at the rail
    const glm::vec3 onDeck = stand;

    if (t < 0.2f) {
        pose = mix(treading(), hanging(), smooth01(0.0f, 0.2f, t));
        feet = inWater + glm::vec3(0.0f, 0.25f * (1.0f - smooth01(0.0f, 0.2f, t)), 0.0f);
    } else if (t < 0.9f) {
        pose = hanging();
        feet = inWater + glm::vec3(0.0f, 0.03f * std::sin(t * 9.0f), 0.0f);
    } else if (t < 1.4f) {
        const float u = smooth01(0.9f, 1.4f, t);
        pose = mix(hanging(), chestOver(), u);
        feet = glm::mix(inWater, pulled, u);
    } else if (t < 2.0f) {
        const float u = smooth01(1.4f, 2.0f, t);
        pose = mix(chestOver(), legOver(), u);
        feet = glm::mix(pulled, astride, u);
    } else if (t < 2.9f) {
        const float u = smooth01(2.0f, 2.9f, t);
        pose = mix(legOver(), crouch(), u);
        // Over the rail in an arc, then down onto the sole.
        feet = glm::mix(astride, onDeck, u) + glm::vec3(0.0f, 0.35f * std::sin(u * 3.14159f), 0.0f);
    } else {
        const float u = smooth01(2.9f, kClimbAboardTime, t);
        pose = mix(crouch(), HumanoidPose(), u);
        feet = onDeck;
    }
}

} // namespace sandbox::motion
