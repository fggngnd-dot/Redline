#include "Animation.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Rotation conventions for this skeleton (bones at rest point straight down
// for limbs, straight up for the spine and head; the body faces +Z):
//   rotX(+a) swings a downward limb BACK, an upward bone FORWARD.
//   rotZ(+a) swings a downward limb toward +X (the body's left).

} // namespace

float strideAdvance(float metres, float speed)
{
    // A full cycle (two steps) is ~1.3 m at a walk and ~2.6 m at a sprint.
    const float cycle = 1.25f + 0.22f * std::max(speed, 0.0f);
    return metres / cycle * 2.0f * kPi;
}

HumanoidPose locomotionPose(const LocomotionState& s)
{
    HumanoidPose p;
    const float walk = smooth01(s.speed / 1.2f);           // 0 standing .. 1 walking
    const float run = smooth01((s.speed - 2.0f) / 4.5f);    // 0 walking .. 1 sprinting
    const float ph = s.phase;
    const float sinP = std::sin(ph), cosP = std::cos(ph);

    // --- Legs ---
    const float thighSwing = walk * (0.38f + 0.45f * run);
    const float kneeLift = walk * (0.55f + 1.05f * run);
    auto leg = [&](int thigh, int shin, int foot, float phase) {
        const float sp = std::sin(phase), cp = std::cos(phase);
        const float t = -thighSwing * sp - 0.10f * run;                    // forward is negative
        const float k = walk * 0.08f + kneeLift * std::pow(std::max(cp, 0.0f), 1.6f) + 0.12f * run;
        p.local[size_t(thigh)] = rotX(t);
        p.local[size_t(shin)] = rotX(k);
        // Keep the foot roughly level, toes up at heel strike, pushing off at the back.
        const float footWorld = t + k;
        p.local[size_t(foot)] = rotX(-footWorld * 0.85f + walk * 0.25f * sp);
    };
    leg(ThighL, ShinL, FootL, ph);
    leg(ThighR, ShinR, FootR, ph + kPi);

    // --- Pelvis and spine ---
    p.pelvisOffset.y = -walk * (0.015f + 0.05f * run) + walk * (0.018f + 0.02f * run) * std::cos(2.0f * ph);
    p.pelvisOffset.x = walk * 0.025f * (1.0f - run) * sinP; // weight shifts over the standing leg
    const float lean = 0.03f + walk * 0.05f + run * 0.20f;
    p.local[Pelvis] = rotY(0.10f * walk * sinP) * rotZ(-0.05f * walk * cosP + s.lean * 0.12f);
    p.local[Spine] = rotX(lean * 0.5f) * rotY(-0.08f * walk * sinP);
    const float breathe = 0.015f * std::sin(s.time * 1.7f) * (1.0f - walk);
    p.local[Chest] = rotX(lean * 0.5f + breathe) * rotY(-0.12f * walk * sinP);
    p.local[Head] = rotX(-lean * 0.8f + 0.03f) * rotY(0.10f * walk * sinP);

    // --- Arms: swing against the legs ---
    const float armSwing = walk * (0.30f + 0.55f * run);
    const float out = 0.07f + 0.10f * run + 0.02f * std::sin(s.time * 0.9f) * (1.0f - walk);
    const float elbow = -(0.18f + walk * 0.25f + run * 1.05f);
    p.local[UpperArmL] = rotZ(out) * rotX(armSwing * sinP);
    p.local[UpperArmR] = rotZ(-out) * rotX(-armSwing * sinP);
    p.local[ForeArmL] = rotX(elbow - run * 0.25f * std::max(-sinP, 0.0f));
    p.local[ForeArmR] = rotX(elbow - run * 0.25f * std::max(sinP, 0.0f));

    // --- In the air: tuck the legs, arms out for balance ---
    if (!s.grounded) {
        const float rising = std::clamp(s.verticalSpeed / 4.0f, -1.0f, 1.0f);
        const float falling = std::clamp(-s.verticalSpeed / 10.0f, 0.0f, 1.0f);
        HumanoidPose air;
        air.local[ThighL] = rotX(-0.55f - 0.2f * rising);
        air.local[ShinL] = rotX(0.95f);
        air.local[FootL] = rotX(-0.2f);
        air.local[ThighR] = rotX(-0.15f + 0.25f * rising);
        air.local[ShinR] = rotX(0.55f);
        air.local[FootR] = rotX(0.1f);
        air.local[Spine] = rotX(0.08f);
        air.local[Chest] = rotX(0.05f);
        air.local[UpperArmL] = rotZ(0.55f + 0.6f * falling) * rotX(-0.35f);
        air.local[UpperArmR] = rotZ(-0.55f - 0.6f * falling) * rotX(-0.15f);
        air.local[ForeArmL] = rotX(-0.6f);
        air.local[ForeArmR] = rotX(-0.45f);
        air.local[Pelvis] = rotX(0.0f);
        p = blendPoses(p, air, 0.85f);
    }
    return p;
}

HumanoidPose bracePose(float time)
{
    HumanoidPose p;
    const float flail = std::sin(time * 9.0f) * 0.25f;
    // Arms forward and out, elbows bent: hands up to catch the fall.
    p.local[UpperArmL] = rotZ(0.6f) * rotX(-1.35f + flail);
    p.local[UpperArmR] = rotZ(-0.6f) * rotX(-1.35f - flail);
    p.local[ForeArmL] = rotX(-0.9f);
    p.local[ForeArmR] = rotX(-0.9f);
    // Curl up a little: hips and knees bent, chin tucked.
    p.local[Spine] = rotX(0.25f);
    p.local[Chest] = rotX(0.2f);
    p.local[Head] = rotX(0.35f);
    p.local[ThighL] = rotX(-0.75f - flail * 0.5f) * rotZ(0.1f);
    p.local[ThighR] = rotX(-0.5f + flail * 0.5f) * rotZ(-0.1f);
    p.local[ShinL] = rotX(1.1f);
    p.local[ShinR] = rotX(0.9f);
    p.local[FootL] = rotX(-0.2f);
    p.local[FootR] = rotX(-0.2f);
    return p;
}

HumanoidPose blendPoses(const HumanoidPose& a, const HumanoidPose& b, float t)
{
    HumanoidPose out;
    for (size_t i = 0; i < out.local.size(); ++i)
        out.local[i] = glm::slerp(a.local[i], b.local[i], t);
    out.pelvisOffset = glm::mix(a.pelvisOffset, b.pelvisOffset, t);
    return out;
}

HumanoidPose cowerPose(float time)
{
    HumanoidPose p;
    const float shake = 0.03f * std::sin(time * 23.0f);
    // Crouched low, curled forward, hands clasped over the head.
    p.pelvisOffset = {0.0f, -0.40f, -0.06f};
    p.local[ThighL] = rotX(-1.35f) * rotZ(0.18f);
    p.local[ThighR] = rotX(-1.25f) * rotZ(-0.18f);
    p.local[ShinL] = rotX(1.95f);
    p.local[ShinR] = rotX(1.85f);
    p.local[FootL] = rotX(-0.55f);
    p.local[FootR] = rotX(-0.55f);
    p.local[Spine] = rotX(0.55f);
    p.local[Chest] = rotX(0.35f + shake);
    p.local[Head] = rotX(0.45f);
    p.local[UpperArmL] = rotZ(0.45f) * rotX(-2.45f + shake);
    p.local[UpperArmR] = rotZ(-0.45f) * rotX(-2.45f - shake);
    p.local[ForeArmL] = rotX(-1.95f);
    p.local[ForeArmR] = rotX(-1.95f);
    return p;
}

HumanoidPose handsUpPose(float time)
{
    HumanoidPose p;
    const float shake = 0.025f * std::sin(time * 19.0f);
    // Arms out to the sides, forearms straight up: "don't shoot".
    p.local[UpperArmL] = rotZ(1.35f + shake) * rotX(-0.25f);
    p.local[UpperArmR] = rotZ(-1.35f - shake) * rotX(-0.25f);
    p.local[ForeArmL] = rotZ(1.65f);
    p.local[ForeArmR] = rotZ(-1.65f);
    p.local[Spine] = rotX(-0.04f);
    p.local[Chest] = rotX(-0.05f + shake);
    p.local[Head] = rotX(0.05f);
    p.local[ThighL] = rotZ(0.06f);
    p.local[ThighR] = rotZ(-0.06f);
    return p;
}

void phoneToEar(HumanoidPose& p)
{
    // Right hand up at the ear, elbow out.
    p.local[UpperArmR] = rotZ(-0.45f) * rotX(-0.55f);
    p.local[ForeArmR] = rotX(-2.35f) * rotZ(0.25f);
    p.local[Head] = p.local[Head] * rotZ(-0.08f);
}

void phoneInHands(HumanoidPose& p)
{
    // Looking down at a phone held in both hands.
    p.local[UpperArmL] = rotZ(0.06f) * rotX(-0.2f);
    p.local[UpperArmR] = rotZ(-0.06f) * rotX(-0.2f);
    p.local[ForeArmL] = rotX(-1.35f) * rotZ(-0.35f);
    p.local[ForeArmR] = rotX(-1.35f) * rotZ(0.35f);
    p.local[Head] = rotX(0.42f);
}

void aimRightArm(HumanoidPose& p, float pitch)
{
    // Right arm straight out at the target, a little across the body.
    p.local[UpperArmR] = rotY(0.0f) * rotZ(0.16f) * rotX(-1.52f - pitch);
    p.local[ForeArmR] = rotX(-0.06f);
    p.local[Chest] = p.local[Chest] * rotY(-0.12f);
}

} // namespace sandbox
