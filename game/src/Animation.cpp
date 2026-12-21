#include <iterator>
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

float strideAdvance(float metres, float speed, motion::Gait gait, uint32_t seed)
{
    // A full cycle (two steps) is ~1.3 m at a walk and ~2.6 m at a sprint.
    const float cycle = motion::strideLength(gait, std::max(speed, 0.0f), seed);
    return metres / std::max(cycle, 0.3f) * 2.0f * kPi;
}

namespace {

HumanoidPose airPose(const LocomotionState& s)
{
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
    return air;
}

} // namespace

HumanoidPose locomotionPose(const LocomotionState& s)
{
    HumanoidPose p;
    // Motion capture first.
    if (motion::locomotion(s.gait, s.speed / (s.legs > 0.3f ? s.legs : 1.0f), s.phase / (2.0f * kPi), s.time, s.seed, p)) {
        // Lean into turns, more the faster they go.
        const float lean = s.lean * 0.10f * std::min(1.0f, 0.3f + s.speed / 4.0f);
        p.local[Pelvis] = rotZ(lean) * p.local[Pelvis];
        if (!s.grounded)
            p = blendPoses(p, airPose(s), 0.85f);
        return p;
    }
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
    if (!s.grounded)
        p = blendPoses(p, airPose(s), 0.85f);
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

// ---- The emergency services ---------------------------------------------------

HumanoidPose kneelPose(float time)
{
    HumanoidPose p;
    const float work = 0.08f * std::sin(time * 6.5f); // chest compressions / working hands
    // Right foot planted ahead (thigh level, shin down), left knee on the ground (shin back along it).
    p.pelvisOffset = {0.0f, -0.46f, -0.05f};
    p.local[ThighR] = rotX(-1.45f) * rotZ(-0.12f);
    p.local[ShinR] = rotX(1.45f);
    p.local[FootR] = rotX(0.0f);
    p.local[ThighL] = rotX(-0.15f) * rotZ(0.08f);
    p.local[ShinL] = rotX(1.55f);
    p.local[FootL] = rotX(0.5f);
    // Leaning over the patient.
    p.local[Spine] = rotX(0.38f + work * 0.4f);
    p.local[Chest] = rotX(0.22f + work);
    p.local[Head] = rotX(0.3f);
    p.local[UpperArmL] = rotZ(-0.12f) * rotX(-0.95f - work);
    p.local[UpperArmR] = rotZ(0.12f) * rotX(-0.95f - work);
    p.local[ForeArmL] = rotX(-0.35f) * rotZ(-0.3f);
    p.local[ForeArmR] = rotX(-0.35f) * rotZ(0.3f);
    return p;
}

HumanoidPose lyingPose()
{
    HumanoidPose p;
    // Arms by the sides, a little out; legs straight; head back.
    p.local[UpperArmL] = rotZ(0.12f);
    p.local[UpperArmR] = rotZ(-0.12f);
    p.local[ForeArmL] = rotX(-0.15f);
    p.local[ForeArmR] = rotX(-0.15f);
    p.local[ThighL] = rotZ(0.04f);
    p.local[ThighR] = rotZ(-0.04f);
    p.local[FootL] = rotX(0.35f);
    p.local[FootR] = rotX(0.35f);
    p.local[Head] = rotX(-0.1f);
    return p;
}

void aimTwoHands(HumanoidPose& p, float pitch)
{
    // Both arms out, hands meeting on the grip in front of the chest-line.
    p.local[UpperArmR] = rotZ(0.32f) * rotX(-1.5f - pitch);
    p.local[ForeArmR] = rotX(-0.08f) * rotZ(0.1f);
    p.local[UpperArmL] = rotZ(-0.62f) * rotX(-1.42f - pitch);
    p.local[ForeArmL] = rotX(-0.35f) * rotZ(-0.35f);
    p.local[Chest] = p.local[Chest] * rotY(-0.1f);
    p.local[Head] = p.local[Head] * rotX(0.06f);
}

void pistolLowReady(HumanoidPose& p)
{
    // Both hands on the pistol, pointed at the ground a couple of metres ahead.
    p.local[UpperArmR] = rotZ(0.2f) * rotX(-0.55f);
    p.local[ForeArmR] = rotX(-0.35f) * rotZ(0.1f);
    p.local[UpperArmL] = rotZ(-0.35f) * rotX(-0.5f);
    p.local[ForeArmL] = rotX(-0.6f) * rotZ(-0.4f);
}

void coverHide(HumanoidPose& p, bool low, float time)
{
    const float breathe = 0.025f * std::sin(time * 2.2f);
    // Compressed ready: elbows tucked to the ribs, the pistol up at the chin
    // with its muzzle to the sky, so it can come up on target in one move.
    p.local[UpperArmR] = rotZ(0.38f) * rotX(-0.45f);
    p.local[ForeArmR] = rotX(-1.85f) * rotZ(0.25f);
    p.local[UpperArmL] = rotZ(-0.5f) * rotX(-0.42f);
    p.local[ForeArmL] = rotX(-1.9f) * rotZ(-0.42f);
    // Hunched in behind it, breathing hard; head down under the top edge.
    p.local[Spine] = p.local[Spine] * rotX(low ? 0.16f : 0.04f);
    p.local[Chest] = p.local[Chest] * rotX((low ? 0.2f : 0.05f) + breathe);
    p.local[Head] = p.local[Head] * rotX(low ? 0.32f : 0.12f);
}

void coverLean(HumanoidPose& p, float side, float amount, float pitch)
{
    aimTwoHands(p, pitch);
    const float a = std::clamp(amount, 0.0f, 1.0f);
    // Lean out from the hips up, a bit more at the chest; the head stays
    // nearer level (a shooter keeps the eyes level over the sights).
    p.local[Spine] = p.local[Spine] * rotZ(side * 0.17f * a);
    p.local[Chest] = p.local[Chest] * rotZ(side * 0.2f * a);
    p.local[Head] = p.local[Head] * rotZ(-side * 0.22f * a);
}

void coverReload(HumanoidPose& p, float t)
{
    coverHide(p, true, 0.0f);
    t = std::clamp(t, 0.0f, 1.0f);
    // Keys: off-hand upper arm (raise, out), forearm bend; gun tilt.
    struct Key {
        float t, upX, upZ, fore, tilt;
    };
    static const Key keys[] = {
        {0.00f, -0.42f, -0.50f, -1.90f, 0.0f},  // both hands on the gun
        {0.15f, -0.30f, -0.30f, -1.55f, 0.65f}, // gun tipped in, magazine dropped
        {0.38f, 0.12f, -0.08f, -0.55f, 0.55f},  // off hand down at the belt pouch
        {0.62f, -0.30f, -0.35f, -1.50f, 0.6f},  // new magazine up into the grip
        {0.74f, -0.42f, -0.50f, -1.90f, 0.45f}, // seated with the heel of the hand
        {0.86f, -0.55f, -0.45f, -1.35f, 0.1f},  // slide pulled back...
        {1.00f, -0.42f, -0.50f, -1.90f, 0.0f},  // ...let go, on the gun again
    };
    size_t i = 0;
    while (i + 2 < std::size(keys) && t > keys[i + 1].t)
        ++i;
    const Key& a = keys[i];
    const Key& b = keys[i + 1];
    float u = std::clamp((t - a.t) / (b.t - a.t), 0.0f, 1.0f);
    u = u * u * (3.0f - 2.0f * u);
    auto mix = [&](float x, float y) { return x + (y - x) * u; };
    p.local[UpperArmL] = rotZ(mix(a.upZ, b.upZ)) * rotX(mix(a.upX, b.upX));
    p.local[ForeArmL] = rotX(mix(a.fore, b.fore)) * rotZ(-0.42f);
    p.local[ForeArmR] = p.local[ForeArmR] * rotY(mix(a.tilt, b.tilt));
    // Eyes on the gun while it's open, back up as it closes.
    p.local[Head] = p.local[Head] * rotX(0.18f * std::sin(t * 3.14159265f));
}

void coverBlindFire(HumanoidPose& p, bool low, float side, float time)
{
    const float shake = 0.05f * std::sin(time * 31.0f);
    if (low) {
        // Gun arm straight up and forward over the top, the body staying down.
        p.local[UpperArmR] = rotZ(0.15f) * rotX(-2.35f + shake);
        p.local[ForeArmR] = rotX(-0.25f);
    } else {
        // Round the corner at arm's length, the shoulder kept behind the edge.
        p.local[UpperArmR] = rotY(side > 0.0f ? -0.45f : 0.95f) * rotX(-1.45f + shake);
        p.local[ForeArmR] = rotX(-0.1f);
    }
    // Off hand braced on the cover in front; head and chest tucked away.
    p.local[UpperArmL] = rotZ(-0.35f) * rotX(-1.05f);
    p.local[ForeArmL] = rotX(-0.9f) * rotZ(-0.3f);
    p.local[Chest] = p.local[Chest] * rotX(0.28f) * rotZ(side * 0.12f);
    p.local[Head] = p.local[Head] * rotX(0.4f) * rotY(-side * 0.35f);
}

void gunKick(HumanoidPose& p, float since)
{
    if (since < 0.0f || since > 0.16f)
        return;
    // Up fast in the first 40 ms, settling back over the rest.
    const float k = since < 0.04f ? since / 0.04f : 1.0f - (since - 0.04f) / 0.12f;
    p.local[UpperArmR] = p.local[UpperArmR] * rotX(-0.1f * k);
    p.local[ForeArmR] = p.local[ForeArmR] * rotX(-0.14f * k);
    p.local[ForeArmL] = p.local[ForeArmL] * rotX(-0.08f * k);
    p.local[Head] = p.local[Head] * rotX(-0.03f * k);
}

void holdHose(HumanoidPose& p, float time)
{
    const float sway = 0.04f * std::sin(time * 2.3f);
    // Nozzle at waist height out front, braced against the kick.
    p.local[UpperArmR] = rotZ(0.25f) * rotX(-0.75f + sway);
    p.local[ForeArmR] = rotX(-0.75f) * rotZ(0.25f);
    p.local[UpperArmL] = rotZ(-0.2f) * rotX(-0.95f + sway);
    p.local[ForeArmL] = rotX(-0.55f) * rotZ(-0.4f);
    p.local[Spine] = p.local[Spine] * rotX(0.12f);
    p.local[ThighL] = p.local[ThighL] * rotX(-0.25f);
    p.local[ShinL] = p.local[ShinL] * rotX(0.3f);
}

void carryHandles(HumanoidPose& p)
{
    // Arms down and a little forward, gripping the handles at hip height.
    p.local[UpperArmL] = rotZ(0.08f) * rotX(-0.32f);
    p.local[UpperArmR] = rotZ(-0.08f) * rotX(-0.32f);
    p.local[ForeArmL] = rotX(-0.55f);
    p.local[ForeArmR] = rotX(-0.55f);
}

void dragByCollar(HumanoidPose& p, float time)
{
    // Bent over, knees bent, both hands low in front gripping a collar or
    // vest straps, heaving backwards a step at a time. (A placeholder the
    // active-ragdoll work can replace with a physical drag.)
    const float heave = 0.08f * std::sin(time * 6.0f);
    p.local[Spine] = p.local[Spine] * rotX(0.35f + heave);
    p.local[Chest] = p.local[Chest] * rotX(0.15f);
    p.local[UpperArmL] = rotZ(0.1f) * rotX(-0.75f - heave);
    p.local[UpperArmR] = rotZ(-0.1f) * rotX(-0.75f - heave);
    p.local[ForeArmL] = rotX(-0.35f);
    p.local[ForeArmR] = rotX(-0.35f);
    p.local[ThighL] = p.local[ThighL] * rotX(-0.25f);
    p.local[ThighR] = p.local[ThighR] * rotX(-0.25f);
    p.local[ShinL] = p.local[ShinL] * rotX(0.35f);
    p.local[ShinR] = p.local[ShinR] * rotX(0.35f);
}

void talkGesture(HumanoidPose& p, float time)
{
    const float g = 0.18f * std::sin(time * 3.1f) + 0.08f * std::sin(time * 7.3f);
    p.local[UpperArmR] = rotZ(-0.2f) * rotX(-0.35f + g * 0.5f);
    p.local[ForeArmR] = rotX(-1.25f - g) * rotZ(0.2f);
    p.local[Head] = p.local[Head] * rotY(0.12f * std::sin(time * 0.9f));
}

void writeNotes(HumanoidPose& p)
{
    // Notebook in the left hand, pen in the right, head down.
    p.local[UpperArmL] = rotZ(-0.05f) * rotX(-0.35f);
    p.local[ForeArmL] = rotX(-1.4f) * rotZ(-0.45f);
    p.local[UpperArmR] = rotZ(0.05f) * rotX(-0.3f);
    p.local[ForeArmR] = rotX(-1.3f) * rotZ(0.55f);
    p.local[Head] = rotX(0.35f);
}

void reachToCuff(HumanoidPose& p, float time)
{
    const float w = 0.06f * std::sin(time * 9.0f);
    p.local[UpperArmL] = rotZ(-0.15f) * rotX(-1.05f + w);
    p.local[UpperArmR] = rotZ(0.15f) * rotX(-1.05f - w);
    p.local[ForeArmL] = rotX(-0.45f);
    p.local[ForeArmR] = rotX(-0.45f);
    p.local[Spine] = p.local[Spine] * rotX(0.2f);
}

void shoulderRadio(HumanoidPose& p)
{
    // Left hand up to the radio on the right shoulder, head turned to it.
    p.local[UpperArmL] = rotZ(-0.35f) * rotX(-0.85f);
    p.local[ForeArmL] = rotX(-1.9f) * rotZ(-0.9f);
    p.local[Head] = p.local[Head] * rotY(-0.25f) * rotX(0.1f);
}

void holdUmbrella(HumanoidPose& p, float time)
{
    // The handle at chest height in front of the right shoulder, the shaft straight up past the
    // head (AmbientView keeps it upright); a little give with each step.
    const float give = 0.03f * std::sin(time * 5.5f);
    p.local[UpperArmR] = rotZ(0.12f) * rotX(-0.38f + give);
    p.local[ForeArmR] = rotX(-1.5f) * rotZ(0.3f);
}

void bundleUp(HumanoidPose& p, float amount, float windSide, bool pockets)
{
    const float k = std::clamp(amount, 0.0f, 1.0f);
    if (k <= 0.0f)
        return;
    // Rounded back and the head down, eyes on the pavement a few steps ahead;
    // turned a touch away from the side the wind comes from.
    p.local[Spine] = rotX(0.09f * k) * p.local[Spine];
    p.local[Chest] = rotX(0.11f * k) * p.local[Chest];
    p.local[Head] = rotY(0.22f * k * windSide) * rotX(0.16f * k) * p.local[Head];
    // Arms: in the pockets (forearms forward to the hip pockets) or clamped in,
    // keeping a little of their swing either way.
    const glm::quat upperL = pockets ? rotZ(-0.02f) * rotX(0.10f) : rotZ(-0.05f) * rotX(-0.12f);
    const glm::quat upperR = pockets ? rotZ(0.02f) * rotX(0.10f) : rotZ(0.05f) * rotX(-0.12f);
    const glm::quat fore = pockets ? rotX(-0.62f) : rotX(-1.05f);
    const float a = k * 0.85f;
    p.local[UpperArmL] = glm::slerp(p.local[UpperArmL], upperL * glm::slerp(glm::quat(1, 0, 0, 0), p.local[UpperArmL], 0.25f), a);
    p.local[UpperArmR] = glm::slerp(p.local[UpperArmR], upperR * glm::slerp(glm::quat(1, 0, 0, 0), p.local[UpperArmR], 0.25f), a);
    p.local[ForeArmL] = glm::slerp(p.local[ForeArmL], fore, a);
    p.local[ForeArmR] = glm::slerp(p.local[ForeArmR], fore, a);
}

} // namespace sandbox
