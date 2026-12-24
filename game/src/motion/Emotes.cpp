#include "motion/Emotes.h"

#include <redline/anim/PoseBlend.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace sandbox::motion {

using redline::anim::Grip;
using redline::anim::Side;
using namespace redline::physics;

namespace {

const EmoteInfo kEmotes[kEmoteCount] = {
    {"Wave", 2.6f},          {"Thumbs up", 2.2f},     {"Point", 2.4f},     {"Shrug", 2.0f},  {"Salute", 2.4f},
    {"Arms crossed", 0.0f},  {"Hands on hips", 0.0f}, {"Facepalm", 2.6f},  {"Cheer", 2.8f},  {"Come here", 2.4f},
};

float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

const EmoteInfo& emoteInfo(Emote e) { return kEmotes[std::clamp(int(e), 0, kEmoteCount - 1)]; }

void EmotePlay::start(Emote e)
{
    if (emote == int(e) && !stopping)
        return;
    if (emote < 0)
        blend = 0.0f;
    emote = int(e);
    time = 0.0f;
    stopping = false;
}

void EmotePlay::step(float dt)
{
    if (emote < 0)
        return;
    time += dt;
    const float length = emoteInfo(Emote(emote)).length;
    if (length > 0.0f && time > length - 0.35f)
        stopping = true;
    blend = stopping ? blend - dt / 0.3f : std::min(1.0f, blend + dt / 0.25f);
    if (stopping && blend <= 0.0f) {
        emote = -1;
        blend = 0.0f;
        stopping = false;
    }
}

GripPair emoteGrips(Emote e, float time)
{
    switch (e) {
    case Emote::Wave: return {Grip::Relaxed, Grip::Open};
    case Emote::ThumbsUp: return {Grip::Relaxed, Grip::ThumbsUp};
    case Emote::Point: return {Grip::Relaxed, Grip::Point};
    case Emote::Shrug: return {Grip::Spread, Grip::Spread};
    case Emote::Salute: return {Grip::Relaxed, Grip::Flat};
    case Emote::CrossArms: return {Grip::Relaxed, Grip::Relaxed};
    case Emote::HandsOnHips: return {Grip::Flat, Grip::Flat};
    case Emote::Facepalm: return {Grip::Relaxed, Grip::Open};
    case Emote::Cheer: return {Grip::Fist, Grip::Fist};
    case Emote::Beckon: return {Grip::Relaxed, std::fmod(time, 0.7f) < 0.35f ? Grip::Open : Grip::Relaxed};
    default: return {};
    }
}

void applyEmote(const EmotePlay& play, const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing)
{
    if (!play.active() || play.blend <= 0.0f)
        return;
    const Emote e = Emote(play.emote);
    const float w = smooth(play.blend);
    const float t = play.time;
    const glm::vec3 fwd = facing * glm::vec3(0, 0, 1), left = facing * glm::vec3(1, 0, 0), up(0, 1, 0);
    const float s = rig.scale();

    // Head and chest first (the arms are placed from where the shoulders end up).
    switch (e) {
    case Emote::Shrug: {
        const float lift = std::sin(std::clamp(t / 1.6f, 0.0f, 1.0f) * 3.14159f);
        pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * glm::angleAxis(0.18f * lift, glm::vec3(0, 0, 1)), w);
        break;
    }
    case Emote::Facepalm:
        pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * glm::angleAxis(0.45f, glm::vec3(1, 0, 0)), w);
        pose.local[Chest] = glm::slerp(pose.local[Chest], pose.local[Chest] * glm::angleAxis(0.12f, glm::vec3(1, 0, 0)), w);
        break;
    case Emote::Cheer:
        pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * glm::angleAxis(-0.25f, glm::vec3(1, 0, 0)), w);
        break;
    case Emote::Salute:
        pose.local[Chest] = glm::slerp(pose.local[Chest], pose.local[Chest] * glm::angleAxis(-0.05f, glm::vec3(1, 0, 0)), w);
        break;
    default: break;
    }

    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    const glm::vec3 shL = world[UpperArmL].position, shR = world[UpperArmR].position;
    const glm::vec3 head = world[Head].position; // the base of the neck
    const glm::vec3 hips = world[Pelvis].position;
    const glm::vec3 face = head + up * (0.13f * s) + fwd * (0.11f * s);

    auto arm = [&](Side side, const glm::vec3& target, const glm::vec3& elbowToward) {
        const glm::vec3 sh = side == Side::Left ? shL : shR;
        redline::anim::solveArmIK(rig, pose, feet, facing, side, target, sh + elbowToward, w,
                                  redline::anim::defaultDetailRig().scaled(s));
    };
    const glm::vec3 outR = -left, outL = left;
    switch (e) {
    case Emote::Wave: {
        const float swing = std::sin(t * 9.0f) * 0.09f * s;
        arm(Side::Right, shR + up * (0.36f * s) + outR * (0.22f * s + swing) + fwd * (0.08f * s), outR * 0.4f - up * 0.3f);
        break;
    }
    case Emote::ThumbsUp:
        arm(Side::Right, shR - up * (0.12f * s) + fwd * (0.38f * s) + outR * (0.02f * s), outR * 0.3f - up * 0.5f);
        break;
    case Emote::Point: {
        const float raise = smooth(t / 0.4f);
        arm(Side::Right, shR + fwd * (0.58f * s * raise + 0.1f) + up * (0.02f * s) - up * (1.0f - raise) * 0.4f * s,
            outR * 0.3f - up * 0.3f);
        break;
    }
    case Emote::Shrug: {
        const float lift = std::sin(std::clamp(t / 1.6f, 0.0f, 1.0f) * 3.14159f);
        for (Side sd : {Side::Left, Side::Right}) {
            const glm::vec3 sh = sd == Side::Left ? shL : shR, out = sd == Side::Left ? outL : outR;
            arm(sd, sh - up * ((0.36f - 0.06f * lift) * s) + out * (0.26f * s) + fwd * (0.2f * s), out * 0.2f - up * 0.6f - fwd * 0.2f);
        }
        break;
    }
    case Emote::Salute:
        arm(Side::Right, face + up * (0.06f * s) + outR * (0.07f * s) - fwd * (0.02f * s), outR * 0.6f + fwd * 0.1f);
        break;
    case Emote::CrossArms: {
        // Each hand tucked under the other elbow, forearms stacked across the chest.
        const glm::vec3 mid = (shL + shR) * 0.5f - up * (0.27f * s) + fwd * (0.2f * s);
        arm(Side::Left, mid + outR * (0.14f * s) + up * (0.02f * s), outL * 0.4f - up * 0.5f + fwd * 0.1f);
        arm(Side::Right, mid + outL * (0.14f * s) - up * (0.03f * s) + fwd * (0.03f * s), outR * 0.4f - up * 0.5f + fwd * 0.1f);
        break;
    }
    case Emote::HandsOnHips:
        arm(Side::Left, hips + outL * (0.17f * s) + up * (0.08f * s) - fwd * (0.01f * s), outL * 0.7f - up * 0.2f - fwd * 0.2f);
        arm(Side::Right, hips + outR * (0.17f * s) + up * (0.08f * s) - fwd * (0.01f * s), outR * 0.7f - up * 0.2f - fwd * 0.2f);
        break;
    case Emote::Facepalm:
        arm(Side::Right, face + fwd * (0.05f * s) - up * (0.02f * s), outR * 0.2f - up * 0.6f + fwd * 0.3f);
        break;
    case Emote::Cheer: {
        const float pump = std::sin(t * 7.0f) * 0.06f * s;
        arm(Side::Left, shL + up * (0.5f * s + pump) + outL * (0.15f * s), outL * 0.6f);
        arm(Side::Right, shR + up * (0.5f * s - pump) + outR * (0.15f * s), outR * 0.6f);
        break;
    }
    case Emote::Beckon: {
        const float curl = std::sin(t * 9.0f) * 0.04f * s;
        arm(Side::Right, shR - up * (0.2f * s) + fwd * (0.36f * s - curl) + outR * (0.06f * s), outR * 0.3f - up * 0.5f);
        break;
    }
    default: break;
    }
}

GripPair phoneCameraGrips(int mode, int gesture)
{
    if (mode == 1)
        return {Grip::Phone, Grip::Phone};
    switch (gesture) {
    case 1: return {Grip::Peace, Grip::Phone};
    case 2: return {Grip::ThumbsUp, Grip::Phone};
    case 3: return {Grip::Point, Grip::Phone};
    case 4: return {Grip::Fist, Grip::Phone};
    case 5: return {Grip::Open, Grip::Phone};
    default: return {Grip::Relaxed, Grip::Phone};
    }
}

void applyPhoneCamera(int mode, int gesture, float time, const glm::vec3& phoneAt, const HumanoidRig& rig, HumanoidPose& pose,
                      const glm::vec3& feet, const glm::quat& facing, float weight)
{
    if (mode <= 0 || weight <= 0.0f)
        return;
    const float w = smooth(weight);
    const glm::vec3 fwd = facing * glm::vec3(0, 0, 1), left = facing * glm::vec3(1, 0, 0), up(0, 1, 0);
    const glm::vec3 outR = -left, outL = left;
    const float s = rig.scale();
    const redline::anim::DetailRig detail = redline::anim::defaultDetailRig().scaled(s);

    if (mode == 2) {
        // The head turns and tips toward the lens; a tough look lifts the chin.
        const glm::quat inv = glm::inverse(facing);
        std::array<BoneTransform, BoneCount> before;
        rig.poseToWorld(pose, feet, facing, before);
        const glm::vec3 toLens = inv * (phoneAt - before[Head].position);
        const float yaw = std::clamp(std::atan2(toLens.x, toLens.z), -0.6f, 0.6f);
        const float pitch = std::clamp(-std::atan2(toLens.y, glm::length(glm::vec2(toLens.x, toLens.z))), -0.5f, 0.4f);
        const float tilt = gesture == 0 ? 0.1f : gesture == 1 ? 0.14f : 0.0f; // a head tilt in the smile and peace sign
        const float chin = gesture == 4 ? -0.18f : 0.0f;
        const glm::quat look = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch * 0.7f + chin, glm::vec3(1, 0, 0)) *
                               glm::angleAxis(tilt, glm::vec3(0, 0, 1));
        pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * look, w);
        pose.local[Chest] = glm::slerp(pose.local[Chest], pose.local[Chest] * glm::angleAxis(yaw * 0.25f, glm::vec3(0, 1, 0)), w);
    } else {
        // Looking at the screen held at the eye: the head down a touch.
        pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * glm::angleAxis(0.08f, glm::vec3(1, 0, 0)), w);
    }

    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    const glm::vec3 shL = world[UpperArmL].position, shR = world[UpperArmR].position;
    const glm::vec3 head = world[Head].position;
    const glm::vec3 face = head + up * (0.13f * s) + fwd * (0.11f * s);
    auto arm = [&](Side side, const glm::vec3& target, const glm::vec3& elbowToward) {
        const glm::vec3 sh = side == Side::Left ? shL : shR;
        redline::anim::solveArmIK(rig, pose, feet, facing, side, target, sh + elbowToward, w, detail);
    };

    if (mode == 1) {
        // Both hands round the phone a forearm's length in front of the eyes, elbows tucked.
        const glm::vec3 at = face + fwd * (0.34f * s) - up * (0.04f * s);
        arm(Side::Right, at + outR * (0.045f * s), outR * 0.35f - up * 0.6f);
        arm(Side::Left, at + outL * (0.045f * s), outL * 0.35f - up * 0.6f);
        return;
    }

    // Selfie: the right hand holds the phone just behind the lens, the arm straight (it stays out of
    // the shot, like a real selfie).
    arm(Side::Right, phoneAt, outR * 0.6f - up * 0.5f);
    // KNOWN GAP (P2): the arm solver falls ~10 cm short this close to his chin, so in the photo the
    // hand still ends up just under or beside the frame; the animation rework's selfie clips should
    // replace these targets.
    // The free hand is posed in the shot, placed in the lens's own frame: how far in front of his
    // face, then out toward his free shoulder, and up, in metres.
    const glm::vec3 lensFwd = glm::normalize(face - phoneAt);
    // "Right" here is toward his free (left) shoulder as the lens sees it, away from the phone arm.
    glm::vec3 lensRight = glm::normalize(glm::cross(lensFwd, up));
    if (glm::dot(shL - shR, lensRight) < 0.0f)
        lensRight = -lensRight;
    const glm::vec3 lensUp = glm::normalize(glm::cross(glm::cross(lensFwd, up), lensFwd));
    const float faceDepth = glm::length(face - phoneAt);
    auto inShot = [&](float before, float right, float lift) {
        // (+0.1 up and 4 cm in: the arm falls that far short of a target this close to his chin.)
        return phoneAt + lensFwd * (faceDepth - before * s) + (lensRight * (right - 0.04f) + lensUp * (lift + 0.1f)) * s;
    };
    switch (gesture) {
    case 1: // peace sign up beside the face
        arm(Side::Left, inShot(0.08f, 0.13f, 0.0f), lensRight * 0.25f - up * 0.8f);
        break;
    case 2: // thumbs up in front of the chest
        arm(Side::Left, inShot(0.12f, 0.07f, -0.17f), lensRight * 0.2f - up * 0.8f);
        break;
    case 3: // pointing at the lens
        arm(Side::Left, inShot(0.18f, 0.05f, -0.12f), lensRight * 0.2f - up * 0.8f);
        break;
    case 4: // a fist up by the chin
        arm(Side::Left, inShot(0.1f, 0.05f, -0.15f), lensRight * 0.2f - up * 0.8f);
        break;
    case 5: { // a wave, up beside the head
        const float swing = std::sin(time * 9.0f) * 0.06f;
        arm(Side::Left, inShot(0.04f, 0.2f + swing, 0.05f), lensRight * 0.4f - up * 0.6f);
        break;
    }
    default: break;
    }
}

void applyRodHold(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing,
                  const glm::vec3& reelHand, const glm::vec3& crankHand, float weight)
{
    if (weight <= 0.0f)
        return;
    const float w = smooth(weight);
    const glm::vec3 fwd = facing * glm::vec3(0, 0, 1), left = facing * glm::vec3(1, 0, 0), up(0, 1, 0);
    const redline::anim::DetailRig detail = redline::anim::defaultDetailRig().scaled(rig.scale());
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    // Eyes on the line: the head down and forward a little.
    pose.local[Head] = glm::slerp(pose.local[Head], pose.local[Head] * glm::angleAxis(0.12f, glm::vec3(1, 0, 0)), w);
    redline::anim::solveArmIK(rig, pose, feet, facing, Side::Right, reelHand, world[UpperArmR].position - left * 0.35f - up * 0.6f + fwd * 0.1f,
                              w, detail);
    redline::anim::solveArmIK(rig, pose, feet, facing, Side::Left, crankHand, world[UpperArmL].position + left * 0.3f - up * 0.6f + fwd * 0.15f,
                              w, detail);
}

} // namespace sandbox::motion
