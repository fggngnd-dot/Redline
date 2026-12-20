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
    // The free hand is posed in the shot itself: placed in the selfie camera's
    // own view (main.cpp puts the lens a hand above the phone hand, looking at
    // his face, 56 degrees tall), x out toward his free shoulder as the picture
    // shows it, y up the picture, z away from the lens, in metres. Kept where
    // the whole hand, fingertips too, lands inside the viewfinder's corners
    // (AnimChecks "Selfie gestures" projects it): a real selfie gesture sits
    // just off the face and below it, not up by the lens.
    const glm::vec3 eye = head + up * (0.12f * s);
    const glm::vec3 reach = glm::normalize(phoneAt - shR);
    const glm::vec3 phoneUp = glm::normalize(up - reach * glm::dot(up, reach));
    const glm::vec3 camPos = phoneAt + phoneUp * (0.1f * s) + glm::normalize(eye - phoneAt) * (0.03f * s);
    const glm::vec3 camFwd = glm::normalize(eye - up * (0.07f * s) - camPos);
    glm::vec3 camRight = glm::normalize(glm::cross(camFwd, up));
    if (glm::dot(shL - shR, camRight) < 0.0f)
        camRight = -camRight;
    const glm::vec3 camUp = glm::normalize(glm::cross(camRight, camFwd)) * (glm::dot(glm::cross(camRight, camFwd), up) < 0.0f ? -1.0f : 1.0f);
    auto inView = [&](float x, float y, float z) { return camPos + (camFwd * z + camRight * x + camUp * y) * s; };
    const glm::vec3 outFree = glm::normalize(shL - shR);
    switch (gesture) {
    case 1: // peace sign beside his cheek, fingers up
        arm(Side::Left, inView(0.17f, -0.13f, 0.42f), outFree * 0.3f - up * 0.9f);
        break;
    case 2: // thumbs up in front of the chest
        arm(Side::Left, inView(0.1f, -0.14f, 0.38f), outFree * 0.2f - up * 0.8f);
        break;
    case 3: // pointing at the lens, the hand low in the corner
        arm(Side::Left, inView(0.09f, -0.15f, 0.4f), outFree * 0.25f - up * 0.8f);
        break;
    case 4: // a fist up by the chin
        arm(Side::Left, inView(0.08f, -0.12f, 0.38f), outFree * 0.2f - up * 0.8f);
        break;
    case 5: { // a wave beside the head, the hand swinging side to side
        const float swing = std::sin(time * 9.0f) * 0.035f;
        arm(Side::Left, inView(0.22f + swing, -0.03f, 0.33f), outFree * 0.8f - up * 0.6f);
        break;
    }
    default: break;
    }
}

} // namespace sandbox::motion
