#include "redline/anim/Skeleton.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>

namespace redline::anim {

using physics::BoneCount;
using physics::BoneTransform;

namespace {

constexpr int D(int d) { return BoneCount + d; } // a detail bone in skeleton numbering

// Helpers turn part of the way from their placing bone toward another.
struct HelperBlend { int toward; float amount; };

const DetailBoneInfo kDetail[DetailCount] = {
    {"Spine1", physics::Spine, true},
    {"Neck", physics::Head, true},
    {"LeftShoulder", physics::Chest, true},
    {"RightShoulder", physics::Chest, true},
    {"LeftHand", physics::ForeArmL, false},
    {"LeftHandThumb1", D(HandL), false},      {"LeftHandThumb2", D(ThumbL1), false},   {"LeftHandThumb3", D(ThumbL2), false},
    {"LeftHandIndex1", D(HandL), false},      {"LeftHandIndex2", D(IndexL1), false},   {"LeftHandIndex3", D(IndexL2), false},
    {"LeftHandMiddle1", D(HandL), false},     {"LeftHandMiddle2", D(MiddleL1), false}, {"LeftHandMiddle3", D(MiddleL2), false},
    {"LeftHandRing1", D(HandL), false},       {"LeftHandRing2", D(RingL1), false},     {"LeftHandRing3", D(RingL2), false},
    {"LeftHandPinky1", D(HandL), false},      {"LeftHandPinky2", D(PinkyL1), false},   {"LeftHandPinky3", D(PinkyL2), false},
    {"RightHand", physics::ForeArmR, false},
    {"RightHandThumb1", D(HandR), false},     {"RightHandThumb2", D(ThumbR1), false},  {"RightHandThumb3", D(ThumbR2), false},
    {"RightHandIndex1", D(HandR), false},     {"RightHandIndex2", D(IndexR1), false},  {"RightHandIndex3", D(IndexR2), false},
    {"RightHandMiddle1", D(HandR), false},    {"RightHandMiddle2", D(MiddleR1), false}, {"RightHandMiddle3", D(MiddleR2), false},
    {"RightHandRing1", D(HandR), false},      {"RightHandRing2", D(RingR1), false},    {"RightHandRing3", D(RingR2), false},
    {"RightHandPinky1", D(HandR), false},     {"RightHandPinky2", D(PinkyR1), false},  {"RightHandPinky3", D(PinkyR2), false},
    {"LeftToeBase", physics::FootL, false},
    {"RightToeBase", physics::FootR, false},
};

const HelperBlend kHelperBlend[kHelperCount] = {
    {physics::Chest, 0.5f},     // spine1: halfway between the lower spine and the chest
    {physics::Chest, 0.5f},     // neck: halfway between the head and the chest
    {physics::UpperArmL, 0.15f}, // clavicles: shrug a little as the arm rises
    {physics::UpperArmR, 0.15f},
};

const char* kCoreNames[BoneCount] = {"Hips",        "Spine",       "Spine2",      "Head",
                                     "LeftArm",     "LeftForeArm", "RightArm",    "RightForeArm",
                                     "LeftUpLeg",   "LeftLeg",     "LeftFoot",    "RightUpLeg",
                                     "RightLeg",    "RightFoot"};

glm::quat shortest(const glm::quat& ref, glm::quat q) { return glm::dot(ref, q) < 0.0f ? -q : q; }

glm::vec3 mirrorX(const glm::vec3& v) { return {-v.x, v.y, v.z}; }
glm::quat mirrorQ(const glm::quat& q) { return {q.w, q.x, -q.y, -q.z}; }

// The left hand's bones measured from MakeHuman's base mesh (CC0) for a
// 1.78 m person, in the forearm's / hand's rest space: hanging straight
// down, palm toward the thigh (-X), thumb forward (+Z).
DetailRig makeDefault()
{
    // Measured on Redline's own body (MakeHuman, young adult male, 1.78 m):
    // each bone's joint relative to its parent's, at rest.
    DetailRig r;
    const glm::vec3 fingers[kFingers][kFingerJoints] = {
        {{-0.0135f, -0.0401f, 0.0281f}, {-0.0304f, -0.0091f, 0.0148f}, {-0.0277f, -0.0250f, 0.0175f}},
        {{-0.0211f, -0.1130f, 0.0338f}, {-0.0114f, -0.0268f, 0.0030f}, {-0.0144f, -0.0222f, 0.0001f}},
        {{-0.0076f, -0.1150f, 0.0074f}, {-0.0141f, -0.0353f, -0.0068f}, {-0.0143f, -0.0267f, -0.0043f}},
        {{-0.0005f, -0.1098f, -0.0138f}, {-0.0100f, -0.0304f, -0.0112f}, {-0.0110f, -0.0245f, -0.0076f}},
        {{0.0000f, -0.1006f, -0.0363f}, {-0.0074f, -0.0201f, -0.0105f}, {-0.0079f, -0.0140f, -0.0072f}},
    };
    r.offset[Spine1] = glm::vec3(0.0f);
    r.offset[Neck] = glm::vec3(0.0f);
    r.offset[ClavicleL] = {0.0235f, 0.1357f, 0.0744f};
    r.offset[ClavicleR] = mirrorX(r.offset[ClavicleL]);
    r.offset[HandL] = {0.0f, -0.2672f, 0.0f};
    r.offset[HandR] = mirrorX(r.offset[HandL]);
    for (int f = 0; f < kFingers; ++f)
        for (int k = 0; k < kFingerJoints; ++k) {
            r.offset[size_t(fingerBone(Side::Left, f, k))] = fingers[f][k];
            r.offset[size_t(fingerBone(Side::Right, f, k))] = mirrorX(fingers[f][k]);
        }
    r.offset[ToeL] = {0.0109f, -0.0447f, 0.1418f};
    r.offset[ToeR] = mirrorX(r.offset[ToeL]);
    r.valid = true;
    return r;
}

// Bending axes from the hand's layout: the fingers close toward the palm
// (the side their natural curl bends to), the thumb folds across it.
void deriveAxes(DetailRig& r)
{
    const glm::vec3 m1 = r.offset[MiddleL1], m2 = m1 + r.offset[MiddleL2], m3 = m2 + r.offset[MiddleL3];
    const glm::vec3 i1 = r.offset[IndexL1], p1 = r.offset[PinkyL1];
    const glm::vec3 along = glm::normalize(m3 - m1);   // down the fingers
    const glm::vec3 across = glm::normalize(i1 - p1);  // little finger -> index (toward the thumb)
    // These are the left hand's offsets: fingers along, thumb across, so the
    // palm faces along x across (a mirror image would face the other way).
    const glm::vec3 palm = glm::normalize(glm::cross(along, across));
    (void)m2;
    r.curlAxis = glm::normalize(glm::cross(along, palm));
    r.spreadAxis = palm;
    for (int f = 1; f < kFingers; ++f) {
        const int j1 = ThumbL1 + f * kFingerJoints;
        glm::vec3 dir = r.offset[size_t(j1 + 1)] + r.offset[size_t(j1 + 2)];
        dir -= palm * glm::dot(dir, palm); // in the palm's plane
        r.fingerCurlAxis[size_t(f)] = glm::length(dir) > 1e-5f ? glm::normalize(glm::cross(glm::normalize(dir), palm)) : r.curlAxis;
    }
    const glm::vec3 t1 = r.offset[ThumbL1], t3 = t1 + r.offset[ThumbL2] + r.offset[ThumbL3];
    const glm::vec3 thumbDir = glm::normalize(t3 - t1);
    const glm::vec3 target = glm::normalize(palm * 0.6f - across + along * 0.3f); // over the palm, toward the little finger
    glm::vec3 axis = glm::cross(thumbDir, target);
    r.thumbCurlAxis = glm::length(axis) > 1e-4f ? glm::normalize(axis) : r.curlAxis;
    r.fingerCurlAxis[0] = r.thumbCurlAxis;
}

} // namespace

const DetailBoneInfo& detailBone(int d) { return kDetail[std::clamp(d, 0, DetailCount - 1)]; }

const char* skeletonBoneName(int b)
{
    if (b >= 0 && b < BoneCount)
        return kCoreNames[b];
    return detailBone(b - BoneCount).name;
}

const DetailRig& defaultDetailRig()
{
    static const DetailRig rig = [] {
        DetailRig r = makeDefault();
        deriveAxes(r);
        return r;
    }();
    return rig;
}

DetailRig DetailRig::scaled(float s) const
{
    DetailRig r = *this;
    for (glm::vec3& o : r.offset)
        o *= s;
    r.scale = scale * s;
    return r;
}

int coreBoneOf(int b)
{
    if (b < 0)
        return physics::Pelvis;
    if (b >= kSkeletonBones)
        return physics::Head;
    while (b >= BoneCount)
        b = kDetail[b - BoneCount].parent;
    return b;
}

DetailRig DetailRig::fromInverseBind(const std::vector<glm::mat4>& inverseBind, int firstDetail, float scale)
{
    DetailRig r = defaultDetailRig();
    r.scale = scale;
    if (firstDetail < BoneCount || int(inverseBind.size()) < firstDetail + DetailCount) {
        for (glm::vec3& o : r.offset)
            o *= scale;
        r.valid = false;
        return r;
    }
    auto skinIndex = [&](int skeletonBone) { return skeletonBone < BoneCount ? skeletonBone : firstDetail + (skeletonBone - BoneCount); };
    for (int d = 0; d < DetailCount; ++d) {
        const glm::mat4& mine = inverseBind[size_t(firstDetail + d)];
        const glm::mat4& parent = inverseBind[size_t(skinIndex(kDetail[d].parent))];
        // inverseBind[d] = translate(-offset) * inverseBind[parent]  =>  parent * inverse(mine) = translate(offset).
        const glm::mat4 rel = parent * glm::inverse(mine);
        r.offset[size_t(d)] = glm::vec3(rel[3]);
    }
    deriveAxes(r);
    r.valid = true;
    return r;
}

glm::quat DetailPose::local(int d) const
{
    if (d >= HandL && d <= PinkyL3)
        return d == HandL ? left.hand : left.finger[size_t(d - HandL - 1)];
    if (d >= HandR && d <= PinkyR3)
        return d == HandR ? right.hand : right.finger[size_t(d - HandR - 1)];
    if (d == ToeL) return toeL;
    if (d == ToeR) return toeR;
    return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

void DetailPose::setLocal(int d, const glm::quat& q)
{
    if (d >= HandL && d <= PinkyL3)
        (d == HandL ? left.hand : left.finger[size_t(d - HandL - 1)]) = q;
    else if (d >= HandR && d <= PinkyR3)
        (d == HandR ? right.hand : right.finger[size_t(d - HandR - 1)]) = q;
    else if (d == ToeL)
        toeL = q;
    else if (d == ToeR)
        toeR = q;
}

const char* gripName(Grip g)
{
    static const char* names[int(Grip::Count)] = {"relaxed", "fist",  "open",   "spread", "point",     "thumbs up",
                                                  "phone",   "phone at ear", "cup", "bottle", "cigarette", "pinch",
                                                  "pistol",  "rifle", "handle", "flat",   "peace", "run"};
    return names[std::clamp(int(g), 0, int(Grip::Count) - 1)];
}

HandPose gripPose(Grip g, Side s, const DetailRig& rig)
{
    // Curl per finger (thumb, index, middle, ring, little) at each joint, in
    // degrees, plus a spread (+ = fanned apart) and a wrist bend (+ = toward the palm).
    struct Shape {
        float curl[kFingers][kFingerJoints];
        float spread;
        float wrist;
    };
    static const Shape shapes[int(Grip::Count)] = {
        // Relaxed: the loose half-curl of a hand at rest.
        {{{8, 10, 8}, {12, 18, 10}, {16, 22, 12}, {20, 26, 14}, {24, 30, 16}}, 0.0f, 4.0f},
        // Fist
        {{{30, 45, 35}, {80, 100, 60}, {85, 100, 60}, {88, 100, 60}, {90, 100, 60}}, -3.0f, 0.0f},
        // Open
        {{{-6, 0, 0}, {2, 2, 0}, {2, 2, 0}, {2, 2, 0}, {2, 2, 0}}, -4.0f, -6.0f},
        // Spread
        {{{-15, -5, 0}, {-4, 0, 0}, {-4, 0, 0}, {-4, 0, 0}, {-4, 0, 0}}, 14.0f, -10.0f},
        // Point
        {{{30, 40, 30}, {0, 4, 2}, {82, 100, 60}, {86, 100, 60}, {88, 100, 60}}, 0.0f, 0.0f},
        // Thumbs up
        {{{-25, -10, 0}, {82, 100, 60}, {85, 100, 60}, {88, 100, 60}, {90, 100, 60}}, 0.0f, 0.0f},
        // Phone (held flat in the palm, thumb hovering over the screen)
        {{{18, 20, 12}, {38, 40, 22}, {44, 44, 26}, {50, 48, 28}, {54, 50, 30}}, -2.0f, 12.0f},
        // Phone at the ear
        {{{20, 24, 14}, {30, 34, 20}, {40, 40, 24}, {46, 44, 26}, {50, 48, 28}}, 0.0f, 20.0f},
        // Cup
        {{{28, 22, 14}, {42, 40, 24}, {46, 42, 26}, {50, 44, 28}, {54, 46, 30}}, 3.0f, 6.0f},
        // Bottle
        {{{34, 30, 18}, {60, 62, 40}, {64, 64, 42}, {68, 66, 44}, {72, 68, 46}}, -2.0f, 4.0f},
        // Cigarette (between index and middle, the rest loose)
        {{{12, 14, 10}, {16, 24, 14}, {18, 26, 16}, {40, 50, 30}, {46, 54, 32}}, 4.0f, -8.0f},
        // Pinch
        {{{40, 30, 24}, {40, 50, 30}, {30, 40, 24}, {34, 44, 26}, {38, 48, 28}}, -2.0f, 6.0f},
        // Pistol (trigger finger along the frame, the others wrapped round the grip)
        {{{38, 30, 20}, {20, 30, 18}, {78, 92, 56}, {82, 94, 58}, {86, 96, 60}}, -2.0f, 0.0f},
        // Rifle (support hand cupped under the handguard)
        {{{20, 18, 12}, {48, 52, 34}, {54, 56, 36}, {58, 58, 38}, {62, 60, 40}}, 0.0f, -4.0f},
        // Handle (a shaft or strap in a full grip)
        {{{40, 34, 22}, {70, 80, 50}, {74, 82, 52}, {78, 84, 54}, {82, 86, 56}}, -3.0f, 2.0f},
        // Flat
        {{{-8, 0, 0}, {-2, 0, 0}, {-2, 0, 0}, {-2, 0, 0}, {-2, 0, 0}}, 2.0f, -25.0f},
        // Peace (index and middle fanned into a V, ring and little folded under the thumb)
        {{{42, 36, 26}, {-2, 0, 0}, {-2, 0, 0}, {84, 100, 60}, {88, 100, 60}}, 16.0f, -4.0f},
        // Run (a loose half fist: fingers folded halfway, not tight, the thumb laid along the index finger's side)
        {{{26, 24, 16}, {44, 56, 34}, {50, 60, 36}, {54, 62, 38}, {58, 64, 40}}, -3.0f, 2.0f},
    };
    const Shape& sh = shapes[std::clamp(int(g), 0, int(Grip::Count) - 1)];
    HandPose out;
    const float deg = 0.01745329f;
    // How far each finger fans from the middle one (thumb, index, middle, ring, little).
    const float fan[kFingers] = {1.0f, 0.6f, 0.0f, -0.6f, -1.1f};
    for (int f = 0; f < kFingers; ++f) {
        const glm::vec3 axis = rig.fingerCurlAxis[size_t(f)];
        for (int k = 0; k < kFingerJoints; ++k) {
            glm::quat q = glm::angleAxis(sh.curl[f][k] * deg, axis);
            if (k == 0 && f > 0)
                q = glm::angleAxis(sh.spread * fan[f] * deg, rig.spreadAxis) * q;
            out.finger[size_t(f * kFingerJoints + k)] = q;
        }
    }
    out.hand = glm::angleAxis(sh.wrist * deg, rig.curlAxis);
    if (s == Side::Right) {
        out.hand = mirrorQ(out.hand);
        for (glm::quat& q : out.finger)
            q = mirrorQ(q);
    }
    return out;
}

void GripState::set(Grip g)
{
    if (g == to)
        return;
    if (g == from && t < 1.0f) { // turning back half way: reverse
        from = to;
        to = g;
        t = 1.0f - t;
        return;
    }
    from = t < 0.5f ? from : to;
    to = g;
    t = 0.0f;
}

void GripState::step(float dt, float seconds)
{
    t = std::min(1.0f, t + dt / std::max(seconds, 1e-3f));
}

HandPose GripState::pose(Side s, const DetailRig& rig) const
{
    HandPose a = gripPose(t >= 1.0f ? to : from, s, rig);
    if (t > 0.0f && t < 1.0f) {
        const float e = t * t * (3.0f - 2.0f * t);
        blendHand(a, gripPose(to, s, rig), e);
    }
    return a;
}

DetailPose HandGrips::pose(const DetailRig& rig) const
{
    DetailPose p;
    p.left = left.pose(Side::Left, rig);
    p.right = right.pose(Side::Right, rig);
    return p;
}

void blendHand(HandPose& a, const HandPose& b, float t)
{
    if (t <= 0.0f)
        return;
    if (t >= 1.0f) {
        a = b;
        return;
    }
    a.hand = glm::normalize(glm::slerp(a.hand, shortest(a.hand, b.hand), t));
    for (size_t i = 0; i < a.finger.size(); ++i)
        a.finger[i] = glm::normalize(glm::slerp(a.finger[i], shortest(a.finger[i], b.finger[i]), t));
}

void blendDetail(DetailPose& a, const DetailPose& b, float t)
{
    blendHand(a.left, b.left, t);
    blendHand(a.right, b.right, t);
    a.toeL = glm::normalize(glm::slerp(a.toeL, shortest(a.toeL, b.toeL), std::clamp(t, 0.0f, 1.0f)));
    a.toeR = glm::normalize(glm::slerp(a.toeR, shortest(a.toeR, b.toeR), std::clamp(t, 0.0f, 1.0f)));
}

void mirrorDetail(DetailPose& pose)
{
    std::swap(pose.left, pose.right);
    std::swap(pose.toeL, pose.toeR);
    for (HandPose* h : {&pose.left, &pose.right}) {
        h->hand = mirrorQ(h->hand);
        for (glm::quat& q : h->finger)
            q = mirrorQ(q);
    }
    pose.toeL = mirrorQ(pose.toeL);
    pose.toeR = mirrorQ(pose.toeR);
}

void detailTransforms(const std::array<BoneTransform, BoneCount>& core, const DetailPose& pose, const DetailRig& rig,
                      std::array<BoneTransform, DetailCount>& out)
{
    auto at = [&](int b) -> const BoneTransform& { return b < BoneCount ? core[size_t(b)] : out[size_t(b - BoneCount)]; };
    for (int d = 0; d < DetailCount; ++d) {
        const BoneTransform& parent = at(kDetail[d].parent);
        BoneTransform t;
        t.position = parent.position + parent.rotation * rig.offset[size_t(d)];
        if (d < kHelperCount) {
            const HelperBlend& hb = kHelperBlend[d];
            const glm::quat toward = core[size_t(hb.toward)].rotation;
            t.rotation = glm::normalize(glm::slerp(parent.rotation, shortest(parent.rotation, toward), hb.amount));
        } else {
            t.rotation = glm::normalize(parent.rotation * pose.local(d));
        }
        out[size_t(d)] = t;
    }
}

BoneTransform gripSocket(const std::array<BoneTransform, DetailCount>& detail, Side s, const DetailRig& rig)
{
    const BoneTransform& hand = detail[size_t(handBone(s))];
    // Midway between the wrist and the middle finger's middle joint, a little in toward the palm.
    const glm::vec3 local = rig.offset[size_t(s == Side::Left ? MiddleL1 : MiddleR1)] * 0.85f +
                            (s == Side::Left ? rig.spreadAxis : mirrorX(rig.spreadAxis)) * 0.022f;
    return {hand.position + hand.rotation * local, hand.rotation};
}

} // namespace redline::anim
