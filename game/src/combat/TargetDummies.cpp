#include "TargetDummies.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::combat {

using namespace redline::physics;

namespace {

glm::quat yawRotation(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Ray against a capsule (segment a-b, radius r). Returns the distance along the ray, or -1.
float rayCapsule(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& b, float r)
{
    const glm::vec3 ba = b - a, oa = o - a;
    const float baba = glm::dot(ba, ba), bard = glm::dot(ba, d), baoa = glm::dot(ba, oa);
    const float rdoa = glm::dot(d, oa), oaoa = glm::dot(oa, oa);
    const float A = baba - bard * bard;
    const float B = baba * rdoa - baoa * bard;
    const float C = baba * oaoa - baoa * baoa - r * r * baba;
    float h = B * B - A * C;
    if (h >= 0.0f && A > 1e-8f) {
        const float t = (-B - std::sqrt(h)) / A;
        const float y = baoa + t * bard;
        if (y > 0.0f && y < baba)
            return t;
    }
    // The rounded ends.
    for (const glm::vec3& c : {a, b}) {
        const glm::vec3 oc = o - c;
        const float bb = glm::dot(oc, d), cc = glm::dot(oc, oc) - r * r;
        h = bb * bb - cc;
        if (h > 0.0f) {
            const float t = -bb - std::sqrt(h);
            if (t >= 0.0f) {
                // Accept only if it's the nearer surface (the cylinder test above covers the middle).
                const glm::vec3 p = o + d * t;
                const float y = glm::dot(p - a, ba);
                if (y <= 0.0f || y >= baba)
                    return t;
            }
        }
    }
    return -1.0f;
}

} // namespace

TargetDummies::TargetDummies(PhysicsWorld& physics, const HumanoidRig& rig) : m_physics(physics), m_rig(rig) {}

TargetDummies::~TargetDummies() { clear(); }

void TargetDummies::clear() { m_dummies.clear(); }

void TargetDummies::spawn(const glm::vec3& feet, float yaw)
{
    if (m_dummies.size() >= kMax)
        m_dummies.erase(m_dummies.begin());
    auto d = std::make_unique<Dummy>();
    d->id = m_nextId++;
    d->look = int(d->id % 4);
    d->feet = feet;
    d->yaw = yaw;
    d->time = float(d->id) * 1.7f; // so they don't all breathe together
    d->ragdoll = std::make_unique<HumanoidRagdoll>(m_physics, m_rig);
    pose(*d);
    d->previous = d->bones;
    m_dummies.push_back(std::move(d));
}

void TargetDummies::spawnRow(const glm::vec3& from, float yaw, float distance, int count)
{
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), right(-fwd.z, 0.0f, fwd.x);
    for (int i = 0; i < count; ++i) {
        const float side = (float(i) - float(count - 1) * 0.5f) * 1.6f;
        glm::vec3 p = from + fwd * (distance + float(i % 2) * 1.5f) + right * side;
        const RayHit hit = m_physics.castRay(p + glm::vec3(0, 3.0f, 0), p - glm::vec3(0, 6.0f, 0));
        if (hit.hit)
            p.y = hit.point.y + 0.01f;
        spawn(p, yaw + 3.14159265f + (float(i) - 1.5f) * 0.12f);
    }
    redline::log::info("Range dummies: " + std::to_string(count) + " standing " + std::to_string(int(distance)) + " m ahead");
}

void TargetDummies::pose(Dummy& d)
{
    LocomotionState loco;
    loco.time = d.time;
    HumanoidPose p = locomotionPose(loco);
    if (d.flinch > 0.0f) {
        // Rock away from the hit: hips and chest give, the head snaps.
        const float f = d.flinch * d.flinch;
        glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), d.flinchDir);
        if (glm::length(axis) > 1e-3f) {
            axis = glm::normalize(axis);
            p.local[Spine] = glm::normalize(glm::angleAxis(0.3f * f, axis) * p.local[Spine]);
            p.local[Chest] = glm::normalize(glm::angleAxis(0.25f * f, axis) * p.local[Chest]);
            if (d.flinchBone == Head)
                p.local[Head] = glm::normalize(glm::angleAxis(0.6f * f, axis) * p.local[Head]);
        }
        // Arms come up a little.
        p.local[UpperArmL] = glm::normalize(glm::angleAxis(-0.5f * f, glm::vec3(1, 0, 0)) * p.local[UpperArmL]);
        p.local[UpperArmR] = glm::normalize(glm::angleAxis(-0.6f * f, glm::vec3(1, 0, 0)) * p.local[UpperArmR]);
        p.local[ForeArmL] = glm::normalize(glm::angleAxis(-0.8f * f, glm::vec3(1, 0, 0)) * p.local[ForeArmL]);
        p.local[ForeArmR] = glm::normalize(glm::angleAxis(-0.9f * f, glm::vec3(1, 0, 0)) * p.local[ForeArmR]);
        p.pelvisOffset.y -= 0.04f * f;
    }
    m_rig.poseToWorld(p, d.feet, yawRotation(d.yaw), d.bones);
}

void TargetDummies::knockDown(Dummy& d, int bone, const glm::vec3& impulse)
{
    d.ragdoll->activate(d.bones, glm::vec3(0.0f));
    // The hit pushes the part it struck, and the whole body a little.
    if (bone >= 0)
        d.ragdoll->addImpulse(bone, impulse * 0.6f);
    for (int b = 0; b < BoneCount; ++b)
        d.ragdoll->addImpulse(b, impulse * (0.4f * humanoidBone(b).mass / 75.0f));
    d.state = Dummy::State::Ragdoll;
    d.stateTime = 0.0f;
    d.stillTime = 0.0f;
}

bool TargetDummies::hit(size_t which, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee)
{
    if (which >= m_dummies.size())
        return false;
    Dummy& d = *m_dummies[which];
    (void)point;
    float mult = 1.0f;
    if (bone == Head) mult = 3.2f;
    else if (bone == ThighL || bone == ThighR || bone == ShinL || bone == ShinR || bone == FootL || bone == FootR) mult = 0.7f;
    else if (bone == UpperArmL || bone == UpperArmR || bone == ForeArmL || bone == ForeArmR) mult = 0.6f;
    const float before = d.health;
    d.health -= damage * mult;

    if (d.state == Dummy::State::Ragdoll || d.state == Dummy::State::Dead) {
        if (bone >= 0)
            d.ragdoll->addImpulse(bone, impulse);
        if (d.state == Dummy::State::Dead)
            d.state = Dummy::State::Ragdoll; // set moving again
        d.stateTime = std::min(d.stateTime, 1.0f);
        d.stillTime = 0.0f;
        return false;
    }
    if (d.state == Dummy::State::GettingUp) {
        // Knocked back down mid-rise.
        d.ragdoll->activate(d.bones, glm::vec3(0.0f));
        d.state = Dummy::State::Standing;
    }
    const bool legs = mult == 0.7f;
    const float push = glm::length(impulse);
    const bool down = d.health <= 0.0f || (melee && push > 90.0f) || (legs && d.health < 45.0f) ||
                      (!melee && push > 60.0f && d.health < 60.0f);
    if (down) {
        knockDown(d, bone, impulse + glm::vec3(0.0f, push * 0.08f, 0.0f));
        return before > 0.0f;
    }
    d.flinch = 1.0f;
    d.flinchBone = bone;
    const glm::vec3 local = glm::inverse(yawRotation(d.yaw)) * impulse;
    d.flinchDir = glm::length(glm::vec2(local.x, local.z)) > 1e-4f ? glm::normalize(glm::vec3(local.x, 0.0f, local.z))
                                                                   : glm::vec3(0, 0, -1);
    // A shove moves them back a step.
    d.feet += glm::vec3(impulse.x, 0.0f, impulse.z) * (melee ? 0.004f : 0.0015f);
    return false;
}

void TargetDummies::beforePhysics(float dt)
{
    for (auto& dp : m_dummies) {
        Dummy& d = *dp;
        d.previous = d.bones;
        d.time += dt;
        d.stateTime += dt;
        switch (d.state) {
        case Dummy::State::Standing:
            d.flinch = std::max(0.0f, d.flinch - dt * 2.6f);
            pose(d);
            break;
        case Dummy::State::Ragdoll: {
            const float speed = d.ragdoll->speed();
            float strength = 0.0f;
            if (d.health > 0.0f && d.stateTime < 2.0f)
                strength = 0.55f * (1.0f - d.stateTime / 2.0f) * std::min(speed, 1.0f);
            if (strength > 0.02f)
                d.ragdoll->driveToward(bracePose(d.time), strength);
            else
                d.ragdoll->goLimp();
            d.stillTime = speed < 0.35f ? d.stillTime + dt : 0.0f;
            const bool settled = d.stillTime > 1.0f || d.ragdoll->asleep();
            if (settled && d.health <= 0.0f && d.stateTime > 1.5f) {
                d.state = Dummy::State::Dead;
            } else if (settled && d.health > 0.0f && d.stateTime > 3.0f) {
                // Back on their feet, facing where the head was.
                const BoneTransform pelvis = d.bones[Pelvis];
                glm::vec3 dir = d.bones[Head].position - pelvis.position;
                dir.y = 0.0f;
                if (glm::length(dir) > 0.2f)
                    d.yaw = std::atan2(dir.x, dir.z);
                const RayHit g = m_physics.castRay(pelvis.position + glm::vec3(0, 0.5f, 0), pelvis.position - glm::vec3(0, 3, 0));
                d.feet = g.hit ? g.point : pelvis.position - glm::vec3(0, 0.3f, 0);
                m_rig.worldToPose(d.bones, d.getUpFrom);
                d.getUpPelvisFrom = pelvis.position;
                d.ragdoll->deactivate();
                d.state = Dummy::State::GettingUp;
                d.stateTime = 0.0f;
            }
            break;
        }
        case Dummy::State::GettingUp: {
            const float t = d.stateTime / 1.2f;
            LocomotionState loco;
            loco.time = d.time;
            const HumanoidPose stand = locomotionPose(loco);
            std::array<BoneTransform, BoneCount> target;
            m_rig.poseToWorld(stand, d.feet, yawRotation(d.yaw), target);
            HumanoidPose blended = blendPoses(d.getUpFrom, stand, smooth01(t / 0.55f));
            const float rise = smooth01((t - 0.15f) / 0.85f);
            blended.local[Pelvis] = glm::slerp(d.getUpFrom.local[Pelvis], target[Pelvis].rotation, rise);
            const glm::vec3 pelvisPos = glm::mix(d.getUpPelvisFrom, target[Pelvis].position, rise);
            for (int b = 0; b < BoneCount; ++b) {
                const int parent = humanoidBone(b).parent;
                if (parent < 0) {
                    d.bones[size_t(b)] = {pelvisPos, glm::normalize(blended.local[Pelvis])};
                } else {
                    const BoneTransform& p = d.bones[size_t(parent)];
                    d.bones[size_t(b)].position = p.position + p.rotation * m_rig.restOffset(b);
                    d.bones[size_t(b)].rotation = glm::normalize(p.rotation * blended.local[size_t(b)]);
                }
            }
            if (t >= 1.0f) {
                d.state = Dummy::State::Standing;
                d.flinch = 0.0f;
            }
            break;
        }
        case Dummy::State::Dead:
            d.ragdoll->goLimp();
            break;
        }
    }
}

void TargetDummies::afterPhysics(const glm::vec3& playerFeet)
{
    for (size_t i = 0; i < m_dummies.size();) {
        Dummy& d = *m_dummies[i];
        if (d.state == Dummy::State::Ragdoll || d.state == Dummy::State::Dead)
            d.ragdoll->read(d.bones);
        const glm::vec3 at = d.bones[Pelvis].position;
        if (glm::length(at - playerFeet) > 250.0f || at.y < -50.0f) {
            m_dummies.erase(m_dummies.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

bool raycastBones(const std::array<BoneTransform, BoneCount>& bones, float scale, const glm::vec3& from,
                  const glm::vec3& dir, float maxDistance, HitResult& hit)
{
    // Quick reject: a 1.2 m sphere around the chest.
    const glm::vec3 oc = from - bones[Spine].position;
    const float b = glm::dot(oc, dir), cc = glm::dot(oc, oc) - 1.44f;
    if (b * b - cc < 0.0f)
        return false;
    bool found = false;
    float best = maxDistance;
    for (int bone = 0; bone < BoneCount; ++bone) {
        const HumanoidBoneInfo& info = humanoidBone(bone);
        const BoneTransform& t = bones[size_t(bone)];
        glm::vec3 a = t.position;
        glm::vec3 e = t.position + t.rotation * (info.boneDirection * (info.length * scale));
        float r = info.radius * scale * 1.15f;
        if (bone == Head) {
            a = t.position + t.rotation * glm::vec3(0.0f, 0.06f, 0.01f);
            e = t.position + t.rotation * glm::vec3(0.0f, 0.16f, 0.02f);
            r = 0.095f;
        }
        const float dist = rayCapsule(from, dir, a, e, r);
        if (dist >= 0.0f && dist < best) {
            best = dist;
            hit.distance = dist;
            hit.bone = bone;
            hit.point = from + dir * dist;
            const glm::vec3 ax = glm::normalize(e - a);
            const glm::vec3 rel = hit.point - a;
            hit.normal = glm::normalize(rel - ax * std::clamp(glm::dot(rel, ax), 0.0f, glm::length(e - a)));
            found = true;
        }
    }
    return found;
}

bool TargetDummies::raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, size_t& which, HitResult& hit) const
{
    bool found = false;
    float best = maxDistance;
    for (size_t i = 0; i < m_dummies.size(); ++i) {
        const Dummy& d = *m_dummies[i];
        if (d.state == Dummy::State::Ragdoll || d.state == Dummy::State::Dead)
            continue; // physics bodies take these
        HitResult h;
        if (raycastBones(d.bones, m_rig.scale(), from, dir, best, h)) {
            best = h.distance;
            which = i;
            hit = h;
            found = true;
        }
    }
    return found;
}

bool TargetDummies::findBody(const JPH::BodyID& body, size_t& which, int& bone) const
{
    for (size_t i = 0; i < m_dummies.size(); ++i) {
        const int b = m_dummies[i]->ragdoll->boneOf(body);
        if (b >= 0) {
            which = i;
            bone = b;
            return true;
        }
    }
    return false;
}

} // namespace sandbox::combat
