#include "crowds/CrowdPoses.h"

#include "Animation.h"
#include "motion/Activities.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::crowds {

using namespace redline::physics;
using motion::Activity;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kRestPelvis = 0.955f; // the rig's pelvis height for a 1.78 m person (as motion/Activities.cpp)

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

const PoseInfo kInfo[] = {
    {"sit", false, 24, 6.0f},
    {"sit and talk", false, 24, 6.0f},
    {"sit and clap", false, 10, 1.0f},
    {"sit and cheer", false, 10, 1.25f},
    {"sit and boo", false, 8, 1.6f},
    {"sit and groan", false, 8, 2.0f},
    {"sit and drink", false, 24, 6.0f},
    {"stand", true, 24, 6.0f},
    {"stand and clap", true, 10, 1.0f},
    {"stand and cheer", true, 10, 1.25f},
    {"stand and boo", true, 8, 1.6f},
    {"stand and groan", true, 8, 2.0f},
    {"the wave", true, 12, 1.5f},
    {"sing along", true, 16, 2.4f},
    {"point", true, 8, 1.2f},
    {"dance", true, 16, 2.0f},
};
static_assert(sizeof(kInfo) / sizeof(kInfo[0]) == size_t(Pose::Count), "one PoseInfo per Pose");

uint32_t mixSeed(int variant, uint32_t salt) { return uint32_t(variant) * 0x9E3779B1u ^ salt; }

// A seated body without the clips: thighs forward, shins down, hips over the seat.
HumanoidPose handSeated(float seatHeight, float scale)
{
    HumanoidPose p;
    p.local[ThighL] = rotX(-1.5f) * rotZ(0.08f);
    p.local[ThighR] = rotX(-1.5f) * rotZ(-0.08f);
    p.local[ShinL] = rotX(1.45f);
    p.local[ShinR] = rotX(1.45f);
    p.local[Spine] = rotX(0.06f);
    p.pelvisOffset = {0.0f, seatHeight + 0.09f * scale - kRestPelvis * scale, -0.42f * scale};
    return p;
}

bool seated(float time, int variant, float seatHeight, float scale, bool talk, HumanoidPose& out)
{
    const Activity a = talk ? Activity::SitTalk : Activity::Sit;
    if (!motion::activityPose(a, time, mixSeed(variant, 0x5EA7u), out)) {
        out = handSeated(seatHeight, scale);
        return false;
    }
    motion::sitAt(a, mixSeed(variant, 0x5EA7u), seatHeight, scale, out);
    return true;
}

bool standing(float time, int variant, HumanoidPose& out)
{
    if (!motion::activityPose(Activity::Wait, time, mixSeed(variant, 0x57A9u), out)) {
        out = HumanoidPose();
        return false;
    }
    return true;
}

// Clapping: forearms up in front of the chest, the hands meeting `rate` times a loop.
void clapArms(HumanoidPose& p, float phase, int variant)
{
    const float c = 0.5f + 0.5f * std::cos(phase * 2.0f * kPi); // 1 = hands apart, 0 = together
    const float lift = variant == 2 ? 0.25f : 0.0f;              // some clap higher, over their heads a little
    p.local[UpperArmL] = rotZ(0.28f + 0.22f * c) * rotX(-0.55f - lift);
    p.local[UpperArmR] = rotZ(-0.28f - 0.22f * c) * rotX(-0.55f - lift);
    p.local[ForeArmL] = rotX(-1.25f) * rotY(-0.55f + 0.35f * c);
    p.local[ForeArmR] = rotX(-1.25f) * rotY(0.55f - 0.35f * c);
    p.local[Head] = p.local[Head] * rotX(-0.04f);
}

// Both arms up, fists pumping (or arms waving side to side).
void cheerArms(HumanoidPose& p, float phase, int variant)
{
    const float s = std::sin(phase * 2.0f * kPi);
    if (variant == 1) {
        // One fist pumping, the other arm out wide.
        p.local[UpperArmR] = rotZ(-2.55f - 0.18f * s) * rotX(-0.25f);
        p.local[ForeArmR] = rotZ(-0.45f - 0.35f * std::max(0.0f, s));
        p.local[UpperArmL] = rotZ(1.9f) * rotX(-0.35f);
        p.local[ForeArmL] = rotZ(0.6f);
    } else {
        const float sway = variant == 2 ? 0.25f * s : 0.0f;
        const float pump = variant == 2 ? 0.0f : 0.14f * s;
        p.local[UpperArmL] = rotZ(2.65f + pump + sway) * rotX(-0.2f);
        p.local[UpperArmR] = rotZ(-2.65f - pump + sway) * rotX(-0.2f);
        p.local[ForeArmL] = rotZ(0.25f + 0.3f * std::max(0.0f, -s));
        p.local[ForeArmR] = rotZ(-0.25f - 0.3f * std::max(0.0f, -s));
    }
    p.local[Head] = p.local[Head] * rotX(-0.18f);
    p.local[Chest] = p.local[Chest] * rotX(-0.08f);
}

// Hands cupped round the mouth, leaning in, the boo in the shoulders.
void booArms(HumanoidPose& p, float phase, int variant)
{
    const float s = std::sin(phase * 2.0f * kPi);
    if (variant == 1) {
        // Thumbs down: both arms out in front, low.
        p.local[UpperArmL] = rotZ(0.2f) * rotX(-1.0f - 0.08f * s);
        p.local[UpperArmR] = rotZ(-0.2f) * rotX(-1.0f - 0.08f * s);
        p.local[ForeArmL] = rotX(-0.3f);
        p.local[ForeArmR] = rotX(-0.3f);
    } else {
        p.local[UpperArmL] = rotZ(0.55f) * rotX(-0.62f);
        p.local[UpperArmR] = rotZ(-0.55f) * rotX(-0.62f);
        p.local[ForeArmL] = rotX(-2.4f) * rotY(-0.45f);
        p.local[ForeArmR] = rotX(-2.4f) * rotY(0.45f);
    }
    p.local[Chest] = p.local[Chest] * rotX(0.1f + 0.03f * s);
    p.local[Head] = p.local[Head] * rotX(-0.12f);
}

// Hands on the head ("oh no"), or one hand over the face.
void groanArms(HumanoidPose& p, float phase, int variant)
{
    const float s = std::sin(phase * 2.0f * kPi) * 0.04f;
    if (variant == 1) {
        p.local[UpperArmR] = rotZ(-0.4f) * rotX(-0.75f);
        p.local[ForeArmR] = rotX(-2.5f) * rotY(0.6f);
        p.local[Head] = p.local[Head] * rotX(0.25f + s);
    } else {
        p.local[UpperArmL] = rotZ(2.05f) * rotX(-0.55f);
        p.local[UpperArmR] = rotZ(-2.05f) * rotX(-0.55f);
        p.local[ForeArmL] = rotZ(1.9f) * rotX(-0.5f);
        p.local[ForeArmR] = rotZ(-1.9f) * rotX(-0.5f);
        p.local[Head] = p.local[Head] * rotX(-0.25f + s);
    }
    p.local[Chest] = p.local[Chest] * rotX(-0.1f);
}

void pointArm(HumanoidPose& p, float phase)
{
    const float jab = std::max(0.0f, std::sin(phase * 2.0f * kPi)) * 0.12f;
    p.local[UpperArmR] = rotZ(-0.12f) * rotX(-1.45f - jab);
    p.local[ForeArmR] = rotX(-0.1f);
    p.local[Chest] = p.local[Chest] * rotY(-0.1f) * rotX(-0.05f);
}

void singSway(HumanoidPose& p, float phase, int variant)
{
    const float s = std::sin(phase * 2.0f * kPi);
    p.local[Spine] = p.local[Spine] * rotZ(0.07f * s);
    p.local[Chest] = p.local[Chest] * rotZ(0.06f * s) * rotX(-0.06f);
    p.local[Head] = p.local[Head] * rotZ(-0.05f * s) * rotX(-0.15f);
    if (variant == 0) {
        // Arms out over the neighbours' shoulders.
        p.local[UpperArmL] = rotZ(1.45f + 0.05f * s) * rotX(-0.15f);
        p.local[UpperArmR] = rotZ(-1.45f + 0.05f * s) * rotX(-0.15f);
        p.local[ForeArmL] = rotZ(-0.2f);
        p.local[ForeArmR] = rotZ(0.2f);
    } else if (variant == 1) {
        // One arm up, waving a cap round.
        p.local[UpperArmR] = rotZ(-2.6f) * rotX(-0.2f);
        p.local[ForeArmR] = rotZ(-0.3f + 0.5f * s);
    }
}

} // namespace

const PoseInfo& poseInfo(Pose p) { return kInfo[std::clamp(int(p), 0, int(Pose::Count) - 1)]; }

bool crowdPose(Pose pose, float time, int variant, float seatHeight, float scale, HumanoidPose& out)
{
    variant = std::clamp(variant, 0, kPoseVariants - 1);
    const PoseInfo& info = poseInfo(pose);
    const float phase = std::fmod(std::max(time, 0.0f) / info.seconds, 1.0f);
    // The clips loop on their own clock; the arm loops on the pose's.
    const float clipTime = time + 1.7f * float(variant);
    bool clips = true;
    switch (pose) {
    case Pose::Sit: clips = seated(clipTime, variant, seatHeight, scale, false, out); break;
    case Pose::SitTalk: clips = seated(clipTime, variant, seatHeight, scale, true, out); break;
    case Pose::SitDrink:
        clips = seated(clipTime, variant, seatHeight, scale, false, out);
        if (clips)
            motion::layerActivity(Activity::Beer, time, mixSeed(variant, 0xBEE5u), out, 1.0f);
        break;
    case Pose::SitClap: clips = seated(clipTime, variant, seatHeight, scale, false, out); clapArms(out, phase, variant); break;
    case Pose::SitCheer:
        clips = seated(clipTime, variant, seatHeight, scale, false, out);
        cheerArms(out, phase, variant);
        out.pelvisOffset.y += 0.04f * std::max(0.0f, std::sin(phase * 2.0f * kPi)) * scale; // bouncing on the seat
        break;
    case Pose::SitBoo: clips = seated(clipTime, variant, seatHeight, scale, false, out); booArms(out, phase, variant); break;
    case Pose::SitGroan: clips = seated(clipTime, variant, seatHeight, scale, false, out); groanArms(out, phase, variant); break;
    case Pose::Stand: clips = standing(clipTime, variant, out); break;
    case Pose::StandClap: clips = standing(clipTime, variant, out); clapArms(out, phase, variant); break;
    case Pose::StandCheer:
        clips = standing(clipTime, variant, out);
        cheerArms(out, phase, variant);
        out.pelvisOffset.y += 0.05f * std::max(0.0f, std::sin(phase * 2.0f * kPi)) * scale; // up on the toes
        break;
    case Pose::StandBoo: clips = standing(clipTime, variant, out); booArms(out, phase, variant); break;
    case Pose::StandGroan: clips = standing(clipTime, variant, out); groanArms(out, phase, variant); break;
    case Pose::StandPoint: clips = standing(clipTime, variant, out); pointArm(out, phase); break;
    case Pose::StandSing: clips = standing(clipTime, variant, out); singSway(out, phase, variant); break;
    case Pose::StandWave: {
        // Up out of the seat with both arms high, and back down: one pass of the wave.
        HumanoidPose sit, up;
        clips = seated(0.3f * float(variant), variant, seatHeight, scale, false, sit);
        standing(0.0f, variant, up);
        cheerArms(up, 0.25f, 0);
        const float w = std::sin(kPi * phase);
        out = blendPoses(sit, up, std::clamp(w * 1.25f, 0.0f, 1.0f));
        break;
    }
    case Pose::Dance:
        if (!motion::activityPose(Activity::Dance, time, mixSeed(variant, 0xDA4Cu), out)) {
            standing(time, variant, out);
            cheerArms(out, phase, 2);
            clips = false;
        }
        break;
    default: out = HumanoidPose(); break;
    }
    return clips;
}

} // namespace sandbox::crowds
