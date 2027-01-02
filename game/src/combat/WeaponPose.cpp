#include "WeaponPose.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

namespace sandbox::combat {

using namespace redline::physics;

namespace {

// Every bone's place in model space for a pose (as HumanoidRig::poseToWorld, without the world).
struct ModelPose {
    std::array<glm::vec3, BoneCount> pos{};
    std::array<glm::quat, BoneCount> rot{};
};

void forwardKinematics(const HumanoidPose& pose, const HumanoidRig& rig, ModelPose& out)
{
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        if (parent < 0) {
            out.pos[size_t(b)] = rig.restJoint(b) + pose.pelvisOffset;
            out.rot[size_t(b)] = pose.local[size_t(b)];
        } else {
            out.pos[size_t(b)] = out.pos[size_t(parent)] + out.rot[size_t(parent)] * rig.restOffset(b);
            out.rot[size_t(b)] = out.rot[size_t(parent)] * pose.local[size_t(b)];
        }
    }
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback)
{
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : fallback;
}

// Two-bone arm IK: puts the palm (`palm`: the hand's grip point in the forearm's space) at `target`, the elbow
// bending toward `pole`. The upper arm's local Z is turned toward the side the forearm bends to,
// so the elbow works as the hinge it is (bending about the bones' X axis). Gives back where the grip point got to
// (short of the target when it is out of reach).
glm::vec3 solveArm(HumanoidPose& pose, const ModelPose& mp, const HumanoidRig& rig, int upper, int fore,
              const glm::vec3& target, const glm::vec3& pole, const glm::vec3& palm,
              const glm::vec3& knuckles = glm::vec3(0.0f), const glm::vec3& indexToward = glm::vec3(0.0f))
{
    const glm::vec3 shoulder = mp.pos[size_t(upper)];
    const float l1 = rig.boneLength(upper);
    const float l2 = std::max(glm::length(palm), 0.05f);
    glm::vec3 v = target - shoulder;
    float dist = glm::length(v);
    const glm::vec3 dir = safeNormalize(v, glm::vec3(0, -1, 0));
    dist = std::clamp(dist, 0.08f, (l1 + l2) * 0.999f);
    const float cosA = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    const glm::vec3 polePerp = safeNormalize(pole - dir * glm::dot(pole, dir), glm::vec3(0, -1, 0));
    const glm::vec3 elbow = shoulder + (dir * cosA + polePerp * sinA) * l1;
    const glm::vec3 hand = shoulder + dir * dist;
    const glm::vec3 u = safeNormalize(elbow - shoulder, dir);
    const glm::vec3 f = safeNormalize(hand - elbow, dir);

    // The way the forearm swings out of the upper arm's line (the hinge's "forward").
    glm::vec3 bend = f - u * glm::dot(f, u);
    if (glm::length(bend) < 1e-3f)
        bend = -polePerp; // straight arm: bend away from the elbow's side
    bend = glm::normalize(bend);
    const glm::vec3 yU = -u;                       // bones extend along their local -Y
    const glm::vec3 zU = glm::normalize(bend - yU * glm::dot(bend, yU));
    const glm::vec3 xU = glm::cross(yU, zU);
    const glm::quat rUpper = glm::quat_cast(glm::mat3(xU, yU, zU));
    const glm::vec3 yF = -f;
    const glm::vec3 xF = glm::normalize(xU - yF * glm::dot(xU, yF));
    const glm::vec3 zF = glm::cross(xF, yF);
    glm::quat rFore = glm::quat_cast(glm::mat3(xF, yF, zF));
    // The grip point isn't quite on the bone's line (the closed hand sits a little to the palm side): turn the
    // forearm that little bit more so the point itself, not the line, ends on the target.
    const glm::vec3 pd = palm / l2;
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    const float c = std::clamp(glm::dot(pd, down), -1.0f, 1.0f);
    if (c < 0.99999f) {
        const glm::vec3 ax = glm::cross(pd, down);
        if (glm::length(ax) > 1e-6f)
            rFore = glm::normalize(rFore * glm::angleAxis(std::acos(c), glm::normalize(ax)));
    }

    // Turned about the elbow-to-grip line (the grip point stays put) until the fist's knuckle line runs the way the
    // handle does, index finger toward indexToward: the hand closes round the grip instead of meeting it side on
    // (first person, the support hand's fingers stood up beside the pistol). REDLINE_OLD_HAND_ROLL=1: as before.
    static const bool oldRoll = std::getenv("REDLINE_OLD_HAND_ROLL") != nullptr;
    if (!oldRoll && glm::dot(indexToward, indexToward) > 1e-6f && glm::dot(knuckles, knuckles) > 1e-6f) {
        const glm::vec3 line = safeNormalize(hand - elbow, f);
        glm::vec3 now = rFore * knuckles;
        glm::vec3 want = indexToward;
        now -= line * glm::dot(now, line);
        want -= line * glm::dot(want, line);
        if (glm::length(now) > 1e-4f && glm::length(want) > 1e-4f) {
            now = glm::normalize(now);
            want = glm::normalize(want);
            float turn = std::atan2(glm::dot(glm::cross(now, want), line), glm::dot(now, want));
            // A forearm turns about 85 degrees either way from where the arm put it (past that the wrist would have
            // to break): it goes as far as that.
            turn = std::clamp(turn, -1.5f, 1.5f);
            rFore = glm::normalize(glm::angleAxis(turn, line) * rFore);
        }
    }

    const int parent = humanoidBone(upper).parent;
    pose.local[size_t(upper)] = glm::normalize(glm::inverse(mp.rot[size_t(parent)]) * rUpper);
    pose.local[size_t(fore)] = glm::normalize(glm::inverse(rUpper) * rFore);
    return hand;
}

float smooth(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

struct Key {
    float t;
    glm::vec3 grip;  // relative to the right shoulder
    glm::vec3 axis;  // which way the weapon points
};

// Interpolates a short list of keyframes at time s (0..1).
template <size_t N>
void sampleKeys(const std::array<Key, N>& keys, float s, glm::vec3& grip, glm::vec3& axis)
{
    size_t i = 0;
    while (i + 2 < N && s > keys[i + 1].t)
        ++i;
    const Key& a = keys[i];
    const Key& b = keys[i + 1];
    const float t = smooth((s - a.t) / std::max(b.t - a.t, 1e-4f));
    grip = glm::mix(a.grip, b.grip, t);
    axis = safeNormalize(glm::mix(a.axis, b.axis, t), b.axis);
}

} // namespace

glm::vec3 HandHold::local(bool left, float scale) const
{
    if (known())
        return palm[left ? 0 : 1];
    if (std::getenv("REDLINE_OLD_WEAPON_GRIP"))
        return glm::vec3(0.0f, -kPalmAlongForearm * scale, 0.0f);
    // Nobody has said (a check, a person with no hands of their own drawn): the default hand round a handle.
    static const HandHold def = [] {
        using namespace redline::anim;
        DetailPose hands;
        hands.left = gripPose(Grip::Handle, Side::Left);
        hands.right = gripPose(Grip::Handle, Side::Right);
        return handHoldFrom(hands, defaultDetailRig());
    }();
    return def.palm[left ? 0 : 1] * scale;
}

glm::vec3 HandHold::knuckleLine(bool left) const
{
    if (known() && knuckles[left ? 0 : 1] != glm::vec3(0.0f))
        return knuckles[left ? 0 : 1];
    if (std::getenv("REDLINE_OLD_WEAPON_GRIP"))
        return glm::vec3(0.0f);
    static const HandHold def = [] {
        using namespace redline::anim;
        DetailPose hands;
        hands.left = gripPose(Grip::Handle, Side::Left);
        hands.right = gripPose(Grip::Handle, Side::Right);
        return handHoldFrom(hands, defaultDetailRig());
    }();
    return def.knuckles[left ? 0 : 1];
}

glm::vec3 HandHold::world(const BoneTransform& fore, bool left, float scale) const
{
    return fore.position + fore.rotation * local(left, scale);
}

HandHold handHoldFrom(const redline::anim::DetailPose& hands, const redline::anim::DetailRig& rig)
{
    using namespace redline::anim;
    HandHold h;
    static const bool old = std::getenv("REDLINE_OLD_WEAPON_GRIP") != nullptr;
    if (old) {
        // Unknown on purpose: HandHold::local falls back to the old point.
        return h;
    }
    // Each forearm at the origin, unturned: the grip socket is then in the forearm's own space.
    std::array<BoneTransform, BoneCount> core;
    for (auto& b : core)
        b = {glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)};
    std::array<BoneTransform, DetailCount> detail;
    detailTransforms(core, hands, rig, detail);
    h.palm[0] = gripSocket(detail, Side::Left, rig).position;
    h.palm[1] = gripSocket(detail, Side::Right, rig).position;
    {
        using namespace redline::anim;
        h.knuckles[0] = safeNormalize(detail[IndexL1].position - detail[PinkyL1].position, glm::vec3(0.0f));
        h.knuckles[1] = safeNormalize(detail[IndexR1].position - detail[PinkyR1].position, glm::vec3(0.0f));
    }
    return h;
}

void applyWeaponHold(HumanoidPose& pose, WeaponHold& hold, const HumanoidRig& rig)
{
    hold.posed = false;
    const bool swinging = hold.swing >= 0.0f;
    const bool reloading = hold.reload >= 0.0f;
    if (hold.style == HoldStyle::Empty && !swinging && !hold.aiming)
        return; // empty hands: arms swing with the walk

    const float s = rig.scale();
    const float pitch = std::clamp(hold.aimPitch, -1.2f, 1.2f);
    const bool raised = hold.aiming && !reloading;
    const bool launcher = hold.style == HoldStyle::Launcher;
    const bool longGun = hold.style == HoldStyle::LongGun || launcher;
    const bool bow = hold.style == HoldStyle::Bow;

    // Lean into the aim: the spine and chest share the pitch, and a long
    // gun turns the shoulders to the side (the bladed stance).
    if (raised && hold.style != HoldStyle::Empty) {
        const glm::quat lean = glm::angleAxis(-pitch * 0.28f, glm::vec3(1, 0, 0));
        pose.local[Spine] = glm::normalize(pose.local[Spine] * lean);
        pose.local[Chest] = glm::normalize(pose.local[Chest] * lean);
        if (longGun || bow)
            pose.local[Chest] = glm::normalize(pose.local[Chest] * glm::angleAxis(bow ? -0.5f : -0.32f, glm::vec3(0, 1, 0)));
        // Keep the head level with the sights.
        pose.local[Head] = glm::normalize(glm::angleAxis(pitch * 0.25f, glm::vec3(1, 0, 0)) *
                                          glm::angleAxis(bow ? 0.45f : longGun ? 0.3f : 0.0f, glm::vec3(0, 1, 0)));
    }
    ModelPose mp;
    forwardKinematics(pose, rig, mp);

    const glm::vec3 shoulderR = mp.pos[UpperArmR], shoulderL = mp.pos[UpperArmL];
    const glm::vec3 mid = (shoulderR + shoulderL) * 0.5f;
    const glm::vec3 aim(0.0f, std::sin(pitch), std::cos(pitch));
    const glm::vec3 aimUp(0.0f, std::cos(pitch), -std::sin(pitch));
    const glm::vec3 left(1.0f, 0.0f, 0.0f);
    const glm::vec3 poleR = glm::normalize(glm::vec3(-0.55f, -1.0f, -0.35f));
    const glm::vec3 poleL = glm::normalize(glm::vec3(0.55f, -1.0f, -0.35f));

    glm::vec3 grip(0.0f), axis(0, 0, 1), up(0, 1, 0);
    glm::vec3 leftHand(0.0f);
    glm::vec3 rightHand(0.0f);
    bool ownRightHand = false; // the right hand isn't on the weapon's grip (a bow's string)
    bool useLeft = false, useRight = true;
    glm::vec3 indexR(0.0f), indexL(0.0f); // which way each index finger's side of the fist points (none: as it falls)

    switch (hold.style) {
    case HoldStyle::Pistol: {
        if (raised) {
            // Both arms out, gun at eye level a little right of centre.
            grip = mid + glm::vec3(-0.06f * s, 0.05f * s, 0.0f) + aim * (0.47f * s) - aimUp * (0.04f * s);
            grip += -aim * (0.06f * hold.kick * s) + aimUp * (0.035f * hold.kick * s);
            axis = safeNormalize(aim + aimUp * (0.22f * hold.kick), aim);
            up = safeNormalize(aimUp - aim * (0.22f * hold.kick), aimUp);
            // The support hand's fist round the shooting hand (its middle 3 cm to the left of the grip, a little lower
            // and back: its fingers over the shooting hand's, the heel of the palm on the grip's side). It stood 4.5 cm
            // out, fingers closing on air beside the gun. REDLINE_OLD_SUPPORT_HAND=1: as before.
            static const bool oldSupport = std::getenv("REDLINE_OLD_SUPPORT_HAND") != nullptr;
            leftHand = oldSupport ? grip + left * (0.045f * s) - aim * (0.03f * s) - aimUp * (0.03f * s)
                                  : grip + left * (0.03f * s) - aim * (0.02f * s) - aimUp * (0.04f * s);
            useLeft = true;
            indexL = up; // the support hand's fingers wrap round the shooting hand's, under the trigger guard
        } else {
            // Held low in the right hand, pointing at the ground ahead.
            grip = shoulderR + glm::vec3(0.02f, -0.46f, 0.14f) * s;
            axis = glm::normalize(glm::vec3(0.05f, -0.75f, 1.0f));
            up = glm::normalize(glm::cross(axis, left));
        }
        break;
    }
    case HoldStyle::LongGun: {
        if (raised) {
            // Butt in the shoulder pocket, cheek on the stock.
            const glm::vec3 pocket = shoulderR + glm::vec3(-0.03f, 0.05f, 0.04f) * s;
            grip = pocket + aim * (0.38f * s) - aimUp * (0.07f * s); // butt plate just in front of the joint
            grip += -aim * (0.07f * hold.kick * s) + aimUp * (0.02f * hold.kick * s);
            axis = safeNormalize(aim + aimUp * (0.12f * hold.kick), aim);
            up = safeNormalize(aimUp - aim * (0.12f * hold.kick), aimUp);
            const float forend = std::min(0.27f, hold.muzzle * 0.42f);
            leftHand = grip + axis * (forend * s) + up * (0.01f * s) + left * (0.01f * s);
            indexL = axis; // under the handguard, fingers up its sides
        } else {
            // Low ready: across the body, muzzle down and forward.
            grip = shoulderR + glm::vec3(0.06f, -0.36f, 0.2f) * s;
            axis = glm::normalize(glm::vec3(0.35f, -0.55f, 1.0f));
            up = glm::normalize(glm::cross(axis, glm::vec3(-1.0f, 0.0f, 0.0f)) * -1.0f);
            if (up.y < 0.0f)
                up = -up;
            leftHand = grip + axis * (0.28f * s);
        }
        useLeft = true;
        break;
    }
    case HoldStyle::Launcher: {
        // (Reloading starts from the shoulder: right after a shot the tube stays up a moment, then comes
        // down for the next rocket, below. Not dropped to the hip the frame it fires, 12-31 PC check.)
        if (raised || reloading) { // (the reload starts from the shoulder even once aiming has let go)
            // The tube on top of the right shoulder, cheek against the guard,
            // right hand on the trigger grip below it, left on the fore grip.
            const glm::vec3 top = shoulderR + glm::vec3(-0.02f, 0.0f, 0.0f) * s;
            grip = top + aim * (0.16f * s) - aimUp * (0.015f * s);
            grip += -aim * (0.05f * hold.kick * s) + aimUp * (0.03f * hold.kick * s);
            axis = safeNormalize(aim + aimUp * (0.1f * hold.kick), aim);
            up = safeNormalize(aimUp - aim * (0.1f * hold.kick), aimUp);
            leftHand = grip + axis * (0.27f * s) + up * (0.02f * s);
        } else {
            // Carried at the hip, muzzle forward and a little down, the
            // venturi behind the elbow.
            grip = shoulderR + glm::vec3(0.04f, -0.42f, 0.16f) * s;
            axis = glm::normalize(glm::vec3(0.12f, -0.18f, 1.0f));
            up = glm::normalize(glm::cross(axis, left));
            if (up.y < 0.0f)
                up = -up;
            leftHand = grip + axis * (0.27f * s) + up * (0.02f * s);
        }
        useLeft = true;
        break;
    }
    case HoldStyle::Throw: {
        // Overhand: wound up behind the shoulder, over the top, released out
        // in front at about head height, then the follow-through down across.
        // Held ready, it's up by the ear, a little in front of the shoulder; the arm only goes back, and not far (14 cm
        // behind the shoulder), in the throw itself. (New Year playtest: held ready in the cocked-back key, the arm was
        // wrenched far behind him the whole time he aimed. REDLINE_OLD_THROW_HOLD=1: as before.)
        static const bool oldHold = std::getenv("REDLINE_OLD_THROW_HOLD") != nullptr;
        static const std::array<Key, 5> kThrowOld = {{
            {0.00f, {0.03f, -0.22f, 0.06f}, {0.0f, 0.3f, 1.0f}},
            {0.30f, {0.06f, 0.14f, -0.22f}, {0.0f, 0.9f, -0.4f}}, // cocked back
            {0.52f, {-0.03f, 0.18f, 0.34f}, {0.0f, 0.4f, 1.0f}},  // let go
            {0.75f, {-0.16f, -0.22f, 0.42f}, {-0.3f, -0.5f, 1.0f}}, // follow through
            {1.00f, {0.03f, -0.45f, 0.12f}, {0.0f, -0.2f, 1.0f}},
        }};
        const Key ready{0.0f, {0.04f, 0.10f, 0.07f}, {0.0f, 0.55f, 1.0f}};
        static const std::array<Key, 5> kThrowNew = {{
            {0.00f, ready.grip, ready.axis},
            {0.30f, {0.05f, 0.15f, -0.14f}, {0.0f, 0.9f, -0.3f}}, // drawn back
            {0.52f, {-0.03f, 0.18f, 0.34f}, {0.0f, 0.4f, 1.0f}},  // let go
            {0.75f, {-0.16f, -0.22f, 0.42f}, {-0.3f, -0.5f, 1.0f}}, // follow through
            {1.00f, {0.03f, -0.45f, 0.12f}, {0.0f, -0.2f, 1.0f}},
        }};
        const std::array<Key, 5>& kThrow = oldHold ? kThrowOld : kThrowNew;
        glm::vec3 rel;
        if (swinging) {
            sampleKeys(kThrow, hold.swing, rel, axis);
        } else if (raised) {
            rel = oldHold ? kThrow[1].grip : ready.grip; // holding it ready
            axis = glm::normalize(oldHold ? kThrow[1].axis : ready.axis);
        } else {
            rel = {0.03f, -0.5f, 0.1f}; // down by the hip
            axis = glm::normalize(glm::vec3(0.0f, -0.3f, 1.0f));
        }
        grip = shoulderR + rel * s;
        up = safeNormalize(glm::cross(axis, left), glm::vec3(0, 1, 0));
        // The free arm points at the target while winding up.
        if (raised || (swinging && hold.swing < 0.55f)) {
            leftHand = shoulderL + aim * (0.5f * s) + glm::vec3(0.06f, -0.04f, 0.0f) * s;
            useLeft = true;
        }
        break;
    }
    case HoldStyle::Bow: {
        // The bow in the left hand; the right draws the string back to the jaw.
        if (raised) {
            leftHand = shoulderL + aim * (0.64f * s) + left * (-0.02f * s) + aimUp * (0.01f * s);
            grip = leftHand;
            axis = aim;
            up = aimUp;
            const glm::vec3 anchor = mid + aimUp * (0.16f * s) + aim * (0.05f * s) - left * (0.06f * s);
            // Released: the hand springs back past the ear for a moment.
            rightHand = anchor - aim * (0.05f * hold.kick * s);
            ownRightHand = true;
        } else {
            leftHand = shoulderL + glm::vec3(0.1f, -0.5f, 0.16f) * s;
            grip = leftHand;
            axis = glm::normalize(glm::vec3(0.0f, -0.35f, 1.0f));
            up = glm::normalize(glm::cross(left, axis));
            useRight = false;
        }
        if (reloading) {
            // Reach over the shoulder for an arrow, then nock it.
            const float r = hold.reload;
            const glm::vec3 quiver = shoulderR + glm::vec3(-0.06f, 0.22f, -0.14f) * s;
            const glm::vec3 nock = grip - axis * (0.12f * s);
            const float t = r < 0.5f ? smooth(r / 0.5f) : 1.0f - smooth((r - 0.5f) / 0.5f);
            rightHand = glm::mix(nock, quiver, t);
            ownRightHand = true;
            useRight = true;
        }
        useLeft = true;
        break;
    }
    case HoldStyle::Bat: {
        static const std::array<Key, 5> kSwing = {{
            {0.00f, {0.10f, -0.14f, 0.16f}, {-0.25f, 0.75f, -0.55f}}, // resting on the shoulder
            {0.30f, {-0.02f, -0.02f, -0.06f}, {-0.35f, 0.55f, -0.75f}}, // cocked back
            {0.52f, {0.24f, -0.12f, 0.46f}, {0.25f, 0.1f, 1.0f}},       // through the ball
            {0.78f, {0.48f, -0.08f, 0.22f}, {1.0f, 0.35f, -0.35f}},     // follow-through
            {1.00f, {0.10f, -0.14f, 0.16f}, {-0.25f, 0.75f, -0.55f}},
        }};
        glm::vec3 rel;
        sampleKeys(kSwing, swinging ? hold.swing : 0.0f, rel, axis);
        grip = shoulderR + rel * s;
        up = safeNormalize(glm::cross(axis, left), glm::vec3(0, 1, 0));
        leftHand = grip - axis * (0.09f * s);
        useLeft = true;
        break;
    }
    case HoldStyle::Knife: {
        static const std::array<Key, 4> kStab = {{
            {0.00f, {0.03f, -0.36f, 0.26f}, {0.0f, 0.25f, 1.0f}},
            {0.32f, {0.0f, -0.24f, 0.08f}, {0.05f, 0.35f, 1.0f}},
            {0.55f, {0.14f, -0.1f, 0.56f}, {0.1f, 0.05f, 1.0f}},
            {1.00f, {0.03f, -0.36f, 0.26f}, {0.0f, 0.25f, 1.0f}},
        }};
        glm::vec3 rel;
        sampleKeys(kStab, swinging ? hold.swing : 0.0f, rel, axis);
        grip = shoulderR + rel * s;
        up = safeNormalize(glm::cross(axis, left), glm::vec3(0, 1, 0));
        break;
    }
    case HoldStyle::Empty: {
        // Fists: guard up while "aiming", a straight right when punching.
        const glm::vec3 guardR = shoulderR + glm::vec3(0.1f, 0.02f, 0.24f) * s;
        const glm::vec3 guardL = shoulderL + glm::vec3(-0.1f, 0.06f, 0.28f) * s;
        grip = guardR;
        if (swinging) {
            const float out = hold.swing < 0.3f ? smooth(hold.swing / 0.3f) : 1.0f - smooth((hold.swing - 0.45f) / 0.55f);
            grip = glm::mix(guardR, shoulderR + glm::vec3(0.14f, 0.03f, 0.6f) * s, std::clamp(out, 0.0f, 1.0f));
        }
        axis = glm::vec3(0, 0, 1);
        leftHand = guardL;
        useLeft = true;
        break;
    }
    }

    // Reloading a launcher: the tube comes off the shoulder and is held across the chest, muzzle up and
    // forward; the left hand reaches over the shoulder to the rocket bag on the back, brings a rocket round
    // and pushes it into the muzzle, then goes back to the fore grip; the tube goes back up. (It took the
    // rifle's magazine change before: the tube stood on end over his shoulder, 12-31 PC check.)
    if (reloading && launcher) {
        const float r = hold.reload;
        const float tiltIn = smooth((r - 0.06f) / 0.16f) * (1.0f - smooth((r - 0.86f) / 0.14f));
        const glm::vec3 lowGrip = mid + glm::vec3(-0.1f, -0.24f, 0.26f) * s;      // the rear grip at the waist
        const glm::vec3 lowAxis = glm::normalize(glm::vec3(0.05f, 0.0f, 1.0f)); // muzzle forward, level (20 degrees up hung the
                                                                                  // tube's back end to his knee)
        grip = glm::mix(grip, lowGrip, tiltIn);
        axis = safeNormalize(glm::mix(axis, lowAxis, tiltIn), axis);
        up = safeNormalize(up - axis * glm::dot(up, axis), glm::vec3(0, 1, 0));
        // The left hand under the tube (it hung below it: the palm sits under what it holds).
        const glm::vec3 fore = grip + axis * (0.27f * s) - up * (0.015f * s);
        // The rocket pouch at the small of his back on the left: down and back, an easy reach (over the shoulder,
        // the arm folded up and the rocket came out by his face: 12-31 PC check).
        const glm::vec3 pouch = shoulderL + glm::vec3(-0.02f, -0.46f, -0.16f) * s;
        const glm::vec3 muzzle = grip + axis * (0.36f * s) + up * (0.03f * s); // under the bore at the muzzle
        const glm::vec3 lined = muzzle + axis * (0.24f * s);                    // a rocket's length out, lined up
        if (r < 0.18f) leftHand = fore;
        else if (r < 0.3f) leftHand = glm::mix(fore, pouch, smooth((r - 0.18f) / 0.12f));
        else if (r < 0.36f) leftHand = pouch;
        else if (r < 0.56f) leftHand = glm::mix(pouch, lined, smooth((r - 0.36f) / 0.2f));
        else if (r < 0.66f) leftHand = glm::mix(lined, muzzle, smooth((r - 0.56f) / 0.1f)); // pushed home
        else leftHand = glm::mix(muzzle, fore, smooth((r - 0.66f) / 0.16f));
        useLeft = true;
    } else if (reloading && hold.style != HoldStyle::Empty && !bow) {
        // Reloading: the gun comes down in front of the chest and the left hand
        // fetches a fresh magazine from the belt.
        const float r = hold.reload;
        const float tiltIn = smooth(r / 0.15f) * (1.0f - smooth((r - 0.85f) / 0.15f));
        const glm::vec3 lowGrip = mid + glm::vec3(-0.04f, -0.12f, 0.3f) * s;
        const glm::vec3 lowAxis = glm::normalize(glm::vec3(0.35f, 0.35f, 1.0f));
        grip = glm::mix(grip, lowGrip, tiltIn);
        axis = safeNormalize(glm::mix(axis, lowAxis, tiltIn), axis);
        up = safeNormalize(up - axis * glm::dot(up, axis), glm::vec3(0, 1, 0));
        const glm::vec3 well = grip + axis * ((longGun ? 0.13f : 0.0f) * s) - up * (0.11f * s);
        const glm::vec3 belt = shoulderL + glm::vec3(-0.06f, -0.5f, 0.08f) * s;
        float toBelt = 0.0f;
        if (r < 0.25f) toBelt = smooth(r / 0.25f);
        else if (r < 0.45f) toBelt = 1.0f;
        else toBelt = 1.0f - smooth((r - 0.45f) / 0.25f);
        leftHand = glm::mix(well, belt, toBelt);
        useLeft = true;
    }

    // First person: the sights up to his eye. The gun keeps its angle and its distance out along the aim; it only
    // moves across it, so the sight line runs through the eye (both hands go with it; the rifle's butt leaves the
    // shoulder pocket by the few centimetres that takes, as a cheek weld does).
    if (raised && hold.atEye && (hold.style == HoldStyle::Pistol || longGun)) {
        const glm::vec3 eye = mp.pos[Head] + mp.rot[Head] * (hold.eyeLocal * s);
        const glm::vec3 side = safeNormalize(glm::cross(up, axis), left); // the weapon's +X (the holder's left)
        const glm::vec3 sightAt = grip + side * (hold.sight.x * s) + up * (hold.sight.y * s) + axis * (hold.sight.z * s);
        glm::vec3 across = eye - sightAt;
        across -= axis * glm::dot(across, axis);
        grip += across;
        leftHand += across;
    }

    // The weapon goes where the hand that holds it got to: a straight arm that can't quite reach (a bow drawn at
    // full stretch, a short person's hands) would leave it hanging in the air in front of the hand.
    static const bool oldGrip = std::getenv("REDLINE_OLD_WEAPON_GRIP") != nullptr;
    const bool leftHolds = !useRight || ownRightHand;
    // The shooting hand's index lies along the frame, thumb side up toward the slide or the receiver.
    if (raised && (hold.style == HoldStyle::Pistol || longGun) && !ownRightHand)
        indexR = up;
    if (indexL == glm::vec3(0.0f) && raised && launcher)
        indexL = up; // the fore grip
    if (useRight) {
        const glm::vec3 at = solveArm(pose, mp, rig, UpperArmR, ForeArmR, ownRightHand ? rightHand : grip, poleR, hold.hands.local(false, s),
                                      hold.hands.knuckleLine(false), indexR);
        if (!leftHolds && !oldGrip)
            grip = at;
    }
    if (useLeft) {
        const glm::vec3 at = solveArm(pose, mp, rig, UpperArmL, ForeArmL, leftHand, poleL, hold.hands.local(true, s),
                                      hold.hands.knuckleLine(true), raised ? indexL : glm::vec3(0.0f));
        if (leftHolds && !oldGrip && glm::length(leftHand - grip) < 1e-4f)
            grip = at;
    }

    hold.gripModel = grip;
    hold.forwardModel = axis;
    hold.upModel = safeNormalize(up - axis * glm::dot(up, axis), glm::vec3(0, 1, 0));
    hold.posed = true;
}

} // namespace sandbox::combat
