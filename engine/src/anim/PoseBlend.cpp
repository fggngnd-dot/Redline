#include "redline/anim/PoseBlend.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline::anim {

using physics::BoneCount;
using physics::BoneTransform;
using physics::HumanoidPose;
using physics::HumanoidRig;

namespace {

glm::quat shortestTo(const glm::quat& from, glm::quat to)
{
    if (glm::dot(from, to) < 0.0f)
        to = -to;
    return to;
}

// Rotation vector (axis * angle) of a quaternion, the short way round.
glm::vec3 toVector(glm::quat q)
{
    if (q.w < 0.0f)
        q = -q;
    const glm::vec3 v(q.x, q.y, q.z);
    const float s = glm::length(v);
    if (s < 1e-7f)
        return v * 2.0f;
    return v * (2.0f * std::atan2(s, q.w) / s);
}

glm::quat fromVector(const glm::vec3& r)
{
    const float angle = glm::length(r);
    if (angle < 1e-7f)
        return glm::normalize(glm::quat(1.0f, r.x * 0.5f, r.y * 0.5f, r.z * 0.5f));
    return glm::angleAxis(angle, r / angle);
}

glm::quat scaled(const glm::quat& q, float t) { return fromVector(toVector(q) * t); }

// The smallest turn taking direction u onto v.
glm::quat between(const glm::vec3& u, const glm::vec3& v)
{
    const float lu = glm::length(u), lv = glm::length(v);
    if (lu < 1e-7f || lv < 1e-7f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 a = u / lu, b = v / lv;
    const float d = glm::dot(a, b);
    if (d < -0.999999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), a);
        if (glm::dot(axis, axis) < 1e-6f)
            axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), a);
        return glm::angleAxis(3.14159265f, glm::normalize(axis));
    }
    const glm::vec3 c = glm::cross(a, b);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

// Critically damped spring decaying x (and its rate v) toward zero.
void decay(glm::vec3& x, glm::vec3& v, float halflife, float dt)
{
    const float y = (4.0f * 0.69314718f) / (std::max(halflife, 1e-4f) + 1e-5f) / 2.0f;
    const glm::vec3 j1 = v + x * y;
    const float e = std::exp(-y * dt);
    x = e * (x + j1 * dt);
    v = e * (v - j1 * y * dt);
}

BoneMask none() { return {}; }

} // namespace

// ---------------------------------------------------------------------------
// Masks

BoneMask BoneMask::full()
{
    BoneMask m;
    m.bone.fill(1.0f);
    m.pelvis = m.leftHand = m.rightHand = m.toes = 1.0f;
    return m;
}

BoneMask BoneMask::upperBody()
{
    BoneMask m = none();
    m.bone[physics::Spine] = 0.5f;
    for (int b : {physics::Chest, physics::Head, physics::UpperArmL, physics::ForeArmL, physics::UpperArmR, physics::ForeArmR})
        m.bone[size_t(b)] = 1.0f;
    m.leftHand = m.rightHand = 1.0f;
    return m;
}

BoneMask BoneMask::arms()
{
    BoneMask m = arm(Side::Left);
    const BoneMask r = arm(Side::Right);
    for (int b = 0; b < BoneCount; ++b)
        m.bone[size_t(b)] = std::max(m.bone[size_t(b)], r.bone[size_t(b)]);
    m.rightHand = 1.0f;
    return m;
}

BoneMask BoneMask::arm(Side s)
{
    BoneMask m = none();
    const bool left = s == Side::Left;
    m.bone[size_t(left ? physics::UpperArmL : physics::UpperArmR)] = 1.0f;
    m.bone[size_t(left ? physics::ForeArmL : physics::ForeArmR)] = 1.0f;
    (left ? m.leftHand : m.rightHand) = 1.0f;
    return m;
}

BoneMask BoneMask::head()
{
    BoneMask m = none();
    m.bone[physics::Head] = 1.0f;
    m.bone[physics::Chest] = 0.25f;
    return m;
}

BoneMask BoneMask::legs()
{
    BoneMask m = none();
    for (int b : {physics::ThighL, physics::ShinL, physics::FootL, physics::ThighR, physics::ShinR, physics::FootR})
        m.bone[size_t(b)] = 1.0f;
    m.pelvis = 1.0f;
    m.toes = 1.0f;
    return m;
}

// ---------------------------------------------------------------------------
// Layers and additive poses

void layerPose(HumanoidPose& base, const HumanoidPose& overlay, const BoneMask& mask, float weight)
{
    for (int b = 0; b < BoneCount; ++b) {
        const float t = std::clamp(mask.bone[size_t(b)] * weight, 0.0f, 1.0f);
        if (t <= 0.0f)
            continue;
        glm::quat& q = base.local[size_t(b)];
        q = glm::normalize(glm::slerp(q, shortestTo(q, overlay.local[size_t(b)]), t));
    }
    const float tp = std::clamp(mask.pelvis * weight, 0.0f, 1.0f);
    base.pelvisOffset += (overlay.pelvisOffset - base.pelvisOffset) * tp;
}

void layerDetail(DetailPose& base, const DetailPose& overlay, const BoneMask& mask, float weight)
{
    const float tl = std::clamp(mask.leftHand * weight, 0.0f, 1.0f);
    const float tr = std::clamp(mask.rightHand * weight, 0.0f, 1.0f);
    const float tt = std::clamp(mask.toes * weight, 0.0f, 1.0f);
    if (tl > 0.0f)
        blendHand(base.left, overlay.left, tl);
    if (tr > 0.0f)
        blendHand(base.right, overlay.right, tr);
    if (tt > 0.0f) {
        base.toeL = glm::normalize(glm::slerp(base.toeL, shortestTo(base.toeL, overlay.toeL), tt));
        base.toeR = glm::normalize(glm::slerp(base.toeR, shortestTo(base.toeR, overlay.toeR), tt));
    }
}

void makeAdditive(const HumanoidPose& pose, const HumanoidPose& reference, HumanoidPose& delta)
{
    for (int b = 0; b < BoneCount; ++b)
        delta.local[size_t(b)] = glm::normalize(glm::inverse(reference.local[size_t(b)]) * pose.local[size_t(b)]);
    delta.pelvisOffset = pose.pelvisOffset - reference.pelvisOffset;
}

void addAdditive(HumanoidPose& base, const HumanoidPose& delta, float weight, const BoneMask& mask)
{
    for (int b = 0; b < BoneCount; ++b) {
        const float t = mask.bone[size_t(b)] * weight;
        if (t == 0.0f)
            continue;
        base.local[size_t(b)] = glm::normalize(base.local[size_t(b)] * scaled(delta.local[size_t(b)], t));
    }
    base.pelvisOffset += delta.pelvisOffset * (mask.pelvis * weight);
}

// ---------------------------------------------------------------------------
// Inertialization

void PoseInertializer::transition()
{
    m_pending = m_haveLast;
}

void PoseInertializer::reset()
{
    m_offset = Track{};
    m_haveLast = m_havePrev = m_pending = m_active = false;
}

void PoseInertializer::update(HumanoidPose& pose, float dt, DetailPose* detail)
{
    dt = std::max(dt, 1e-4f);
    if (m_pending) {
        m_pending = false;
        // The leftover offset: where the old source was (its last output, offsets
        // included) relative to the new one, and how fast the old source moved.
        const float vdt = std::max(m_lastDt, 1e-4f);
        for (int b = 0; b < BoneCount; ++b) {
            const glm::quat& last = m_last.local[size_t(b)];
            m_offset.x[size_t(b)] = toVector(last * glm::inverse(pose.local[size_t(b)]));
            m_offset.v[size_t(b)] = m_havePrev ? toVector(last * glm::inverse(m_prev.local[size_t(b)])) / vdt : glm::vec3(0.0f);
        }
        m_offset.px = m_last.pelvisOffset - pose.pelvisOffset;
        m_offset.pv = m_havePrev ? (m_last.pelvisOffset - m_prev.pelvisOffset) / vdt : glm::vec3(0.0f);
        if (detail) {
            for (int i = 0; i < kPosedCount; ++i) {
                const int d = kHelperCount + i;
                const glm::quat last = m_lastDetail.local(d);
                m_offset.dx[size_t(i)] = toVector(last * glm::inverse(detail->local(d)));
                m_offset.dv[size_t(i)] = m_havePrev ? toVector(last * glm::inverse(m_prevDetail.local(d))) / vdt : glm::vec3(0.0f);
            }
        } else {
            m_offset.dx.fill(glm::vec3(0.0f));
            m_offset.dv.fill(glm::vec3(0.0f));
        }
        m_active = true;
    }

    if (m_active) {
        float biggest = 0.0f;
        for (int b = 0; b < BoneCount; ++b) {
            decay(m_offset.x[size_t(b)], m_offset.v[size_t(b)], halflife, dt);
            pose.local[size_t(b)] = glm::normalize(fromVector(m_offset.x[size_t(b)]) * pose.local[size_t(b)]);
            biggest = std::max(biggest, glm::length(m_offset.x[size_t(b)]));
        }
        decay(m_offset.px, m_offset.pv, halflife, dt);
        pose.pelvisOffset += m_offset.px;
        biggest = std::max(biggest, glm::length(m_offset.px) * 10.0f);
        if (detail) {
            for (int i = 0; i < kPosedCount; ++i) {
                const int d = kHelperCount + i;
                decay(m_offset.dx[size_t(i)], m_offset.dv[size_t(i)], halflife, dt);
                detail->setLocal(d, glm::normalize(fromVector(m_offset.dx[size_t(i)]) * detail->local(d)));
                biggest = std::max(biggest, glm::length(m_offset.dx[size_t(i)]));
            }
        }
        if (biggest < 1e-4f)
            m_active = false;
    }

    m_prev = m_last;
    m_last = pose;
    if (detail) {
        m_prevDetail = m_lastDetail;
        m_lastDetail = *detail;
    }
    m_havePrev = m_haveLast;
    m_haveLast = true;
    m_lastDt = dt;
}

// ---------------------------------------------------------------------------
// Two-bone IK

void twoBoneIK(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& t, const glm::vec3& hint,
               const glm::quat& aRot, const glm::quat& bRot, glm::quat& aLocal, glm::quat& bLocal)
{
    (void)bRot; // the middle joint's turn is found from positions; kept for symmetry with other solvers
    const float lab = glm::length(b - a), lbc = glm::length(c - b);
    if (lab < 1e-5f || lbc < 1e-5f)
        return;
    glm::vec3 at = t - a;
    float lat = glm::length(at);
    if (lat < 1e-5f)
        return;
    const glm::vec3 dir = at / lat;
    lat = std::clamp(lat, std::abs(lab - lbc) + 1e-4f, lab + lbc - 1e-4f);

    // Which way the middle joint bends: toward the hint, else the way it bends now.
    glm::vec3 side = hint - a;
    side -= dir * glm::dot(side, dir);
    if (glm::length(side) < 1e-5f) {
        side = b - a;
        side -= dir * glm::dot(side, dir);
    }
    if (glm::length(side) < 1e-5f) {
        side = glm::cross(dir, glm::vec3(1.0f, 0.0f, 0.0f));
        if (glm::length(side) < 1e-5f)
            side = glm::cross(dir, glm::vec3(0.0f, 0.0f, 1.0f));
    }
    side = glm::normalize(side);

    // Law of cosines: the angle at a between a->t and a->b.
    const float cosA = std::clamp((lab * lab + lat * lat - lbc * lbc) / (2.0f * lab * lat), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    const glm::vec3 bNew = a + (dir * cosA + side * sinA) * lab;
    const glm::vec3 tNew = a + dir * lat;

    const glm::quat qa = between(b - a, bNew - a);
    const glm::quat qb = between(qa * (c - b), tNew - bNew);

    const glm::quat aRotInv = glm::inverse(aRot);
    aLocal = glm::normalize(aLocal * (aRotInv * qa * aRot));
    // bLocal = inverse(aRot) * bRot  ->  inverse(qa * aRot) * (qb * qa * bRot).
    bLocal = glm::normalize(aRotInv * glm::inverse(qa) * qb * qa * aRot * bLocal);
}

namespace {

float solveLimb(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing, int upper, int lower,
                const glm::vec3& endOffset, const glm::vec3& target, const glm::vec3& hint, float weight)
{
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, feet, facing, world);
    const BoneTransform& A = world[size_t(upper)];
    const BoneTransform& B = world[size_t(lower)];
    const glm::vec3 c = B.position + B.rotation * endOffset;
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (weight > 0.0f) {
        glm::quat aLocal = pose.local[size_t(upper)], bLocal = pose.local[size_t(lower)];
        twoBoneIK(A.position, B.position, c, target, hint, A.rotation, B.rotation, aLocal, bLocal);
        glm::quat& qa = pose.local[size_t(upper)];
        glm::quat& qb = pose.local[size_t(lower)];
        qa = glm::normalize(glm::slerp(qa, shortestTo(qa, aLocal), weight));
        qb = glm::normalize(glm::slerp(qb, shortestTo(qb, bLocal), weight));
    }
    rig.poseToWorld(pose, feet, facing, world);
    const BoneTransform& B2 = world[size_t(lower)];
    return glm::length(B2.position + B2.rotation * endOffset - target);
}

} // namespace

float solveArmIK(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing, Side side,
                 const glm::vec3& target, const glm::vec3& hint, float weight, const DetailRig& detail)
{
    const bool left = side == Side::Left;
    glm::vec3 wrist = detail.offset[size_t(handBone(side))];
    if (!detail.valid)
        wrist *= rig.scale();
    return solveLimb(rig, pose, feet, facing, left ? physics::UpperArmL : physics::UpperArmR, left ? physics::ForeArmL : physics::ForeArmR,
                     wrist, target, hint, weight);
}

float solveLegIK(const HumanoidRig& rig, HumanoidPose& pose, const glm::vec3& feet, const glm::quat& facing, Side side,
                 const glm::vec3& target, const glm::vec3& hint, float weight)
{
    const bool left = side == Side::Left;
    const int foot = left ? physics::FootL : physics::FootR;
    return solveLimb(rig, pose, feet, facing, left ? physics::ThighL : physics::ThighR, left ? physics::ShinL : physics::ShinR,
                     rig.restOffset(foot), target, hint, weight);
}

} // namespace redline::anim
