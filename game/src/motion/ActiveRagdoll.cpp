#include "ActiveRagdoll.h"

#include "../Animation.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::motion {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kGravity = 9.81f;

glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotZ(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

glm::vec3 flat(const glm::vec3& v) { return {v.x, 0.0f, v.z}; }

// The shortest rotation taking direction a to direction b (both unit length).
glm::quat rotationBetween(const glm::vec3& a, const glm::vec3& b)
{
    const float d = glm::dot(a, b);
    if (d > 0.99999f)
        return glm::quat(1, 0, 0, 0);
    if (d < -0.99999f)
        return glm::angleAxis(kPi, glm::vec3(1, 0, 0));
    const glm::vec3 axis = glm::normalize(glm::cross(a, b));
    return glm::angleAxis(std::acos(std::clamp(d, -1.0f, 1.0f)), axis);
}

// Strongest torque each muscle makes (N·m) for a 75 kg, 1.78 m adult: the
// joint between the bone and its parent.
constexpr std::array<float, BoneCount> kMuscle = {
    0.0f,   // pelvis (no parent)
    420.0f, // spine (lower back)
    360.0f, // chest
    45.0f,  // head (neck)
    70.0f, 40.0f, 70.0f, 40.0f,     // shoulders, elbows
    380.0f, 320.0f, 110.0f,         // left hip, knee, ankle
    380.0f, 320.0f, 110.0f,         // right
};

bool isLeg(int b) { return b >= ThighL; }
bool isArm(int b) { return b >= UpperArmL && b <= ForeArmR; }

} // namespace

ActiveRagdoll::ActiveRagdoll(HumanoidRagdoll& ragdoll) : m_ragdoll(ragdoll), m_rig(ragdoll.rig()) {}

const char* ActiveRagdoll::modeName() const
{
    switch (m_mode) {
    case Mode::Off: return "off";
    case Mode::Balancing: return "staggering";
    case Mode::Falling: return "falling";
    case Mode::Down: return "down";
    case Mode::Dead: return "dead";
    }
    return "?";
}

void ActiveRagdoll::start(float facing, const HumanoidPose& stance, uint32_t seed)
{
    m_mode = Mode::Balancing;
    m_stance = stance;
    m_seed = seed;
    m_time = 0.0f;
    m_facing = facing;
    m_balance = 1.0f;
    m_grabTime = -1.0f;
    m_grabs = 0;
    m_shaken = 0.0f;
    m_calm = 0.0f;
    m_fallTime = m_downTime = m_still = 0.0f;
    m_dying = 0.0f;
    m_legsGoing = false;
    m_fatal = false;
    m_steps = 0;
    m_woundBone = -1;
    m_ragdoll.read(m_bones);
    m_root = flat(m_bones[Pelvis].position);
    m_rootVel = flat(m_ragdoll.velocity(Pelvis));
    m_targetHips = m_bones[Pelvis].rotation;
    m_targetPelvis = m_bones[Pelvis].position;
    for (int s = 0; s < 2; ++s) {
        Leg& leg = m_legs[size_t(s)];
        leg = Leg{};
        leg.anchor = m_bones[size_t(s == 0 ? FootL : FootR)].position;
        leg.planted = true;
    }
}

void ActiveRagdoll::startFalling(float facing, uint32_t seed)
{
    start(facing, HumanoidPose{}, seed);
    m_balance = 0.0f;
    m_mode = Mode::Falling;
    m_fallDir = glm::vec3(std::sin(facing), 0.0f, std::cos(facing));
}

void ActiveRagdoll::hit(const Hit& impact)
{
    const float mass = m_rig.mass();
    const int bone = std::clamp(impact.bone, 0, BoneCount - 1);
    glm::vec3 point = impact.point;
    if (glm::length(point) < 1e-3f) {
        const BoneTransform t = m_ragdoll.boneTransform(bone);
        point = t.position + t.rotation * glm::vec3(0.0f, isLeg(bone) || isArm(bone) ? -0.15f : 0.12f, 0.0f);
    }
    using K = Hit::Kind;
    // A bullet barely pushes a body (a 9 mm round carries ~3 kg·m/s): the
    // jolt of someone on their feet is mostly their own flinch, so the
    // physical shove on a balancing body is kept small and the balance loss
    // below does the rest. (Down or dead, the body still jerks with it.)
    const float shove = impact.kind == K::Bullet && m_mode == Mode::Balancing && !impact.fatal ? 0.25f : 1.0f;
    if (glm::length(impact.impulse) > 1e-4f)
        m_ragdoll.addImpulseAt(bone, impact.impulse * shove, point);

    const float j = glm::length(impact.impulse);
    float loss = 0.0f;
    switch (impact.kind) {
    case K::Push: loss = j / (mass * 2.4f); break;
    case K::Blow: loss = 0.15f + j / (mass * 2.0f) + impact.severity * 0.4f; break;
    // A bullet hurts more than it pushes (the shove of a handgun round is small):
    // one rocks them, two or three in quick succession put them down.
    case K::Bullet: loss = 0.08f + impact.severity * 0.35f + j / (mass * 4.0f); break;
    case K::Vehicle: loss = 2.0f; break;
    case K::Blast: loss = 0.25f + j / (mass * 2.2f); break;
    }
    // A hit to the legs takes the legs away; a head hit dazes.
    if (bone >= ThighL)
        loss *= 1.35f;
    if (bone == Head)
        loss *= 1.25f;
    if (impact.kind != K::Vehicle)
        loss /= m_toughness;
    m_balance -= loss;
    m_shaken = std::min(1.0f, m_shaken + 0.35f + loss);
    m_calm = 0.0f;
    if (glm::length(flat(impact.impulse)) > 1e-3f)
        m_fallDir = glm::normalize(flat(impact.impulse));

    // A wound to clutch (not a limb's own hand).
    if ((impact.kind == K::Bullet || impact.kind == K::Blow) && bone != ForeArmL && bone != ForeArmR) {
        const BoneTransform t = m_ragdoll.boneTransform(bone);
        m_woundBone = bone;
        m_woundLocal = glm::inverse(t.rotation) * (point - t.position);
        const BoneTransform chest = m_ragdoll.boneTransform(Chest);
        const float side = glm::dot(point - chest.position, chest.rotation * glm::vec3(1, 0, 0));
        m_woundHand = side >= 0.0f ? 0 : 1; // same side's hand (0 left)
        if (bone == UpperArmL)
            m_woundHand = 1;
        if (bone == UpperArmR)
            m_woundHand = 0;
        m_woundTime = 0.0f;
    }
    if (impact.fatal)
        kill();
    else if (impact.collapse)
        collapse();
    if (m_mode == Mode::Down && m_hitsKeepDown) {
        m_downTime = std::min(m_downTime, 0.3f);
        m_still = 0.0f;
    }
    if (m_mode == Mode::Balancing && (impact.kind == K::Vehicle || (impact.kind == K::Blast && m_balance < 0.0f))) {
        m_mode = Mode::Falling;
        m_fallTime = 0.0f;
    }
}

void ActiveRagdoll::kill()
{
    if (!m_legsGoing)
        m_dying = 0.0f;
    m_legsGoing = true;
    m_fatal = true;
}

void ActiveRagdoll::collapse()
{
    if (!m_legsGoing)
        m_dying = -0.5f - 0.4f * float(m_seed % 5u) / 4.0f; // a stagger first (counts up to 0)
    m_legsGoing = true;
}

void ActiveRagdoll::readBody(PhysicsWorld& world)
{
    for (int b = 0; b < BoneCount; ++b)
        m_bones[size_t(b)] = m_ragdoll.boneTransform(b);
    m_com = m_ragdoll.centerOfMass();
    m_comVel = m_ragdoll.centerOfMassVelocity();
    const RayHit g = world.castRay(m_com + glm::vec3(0, 0.2f, 0), m_com - glm::vec3(0, 3.0f, 0));
    if (g.hit)
        m_groundY = g.point.y;
    const float ankle = m_rig.restJoint(FootL).y;
    for (int s = 0; s < 2; ++s) {
        const glm::vec3 a = m_bones[size_t(s == 0 ? FootL : FootR)].position;
        const RayHit h = world.castRay(a + glm::vec3(0, 0.3f, 0), a - glm::vec3(0, 0.6f, 0));
        m_footGround[size_t(s)] = h.hit ? h.point.y : m_groundY;
        m_footContact[size_t(s)] = a.y - m_footGround[size_t(s)] < ankle + 0.07f;
    }
}

void ActiveRagdoll::legIk(int side, const glm::vec3& ankle, HumanoidPose& pose) const
{
    const int thigh = side == 0 ? ThighL : ThighR, shin = thigh + 1, foot = thigh + 2;
    // Solved in the target body (where the hips should be), which the
    // ragdoll's muscles and core then follow.
    const glm::quat hips = m_targetHips;
    const glm::vec3 hip = m_targetPelvis + hips * m_rig.restOffset(thigh);
    const float l1 = std::abs(m_rig.restOffset(shin).y);
    const float l2 = std::abs(m_rig.restOffset(foot).y);
    glm::vec3 u = glm::inverse(hips) * (ankle - hip);
    float d = glm::length(u);
    if (d < 1e-4f)
        return;
    u /= d;
    d = std::clamp(d, 0.25f * (l1 + l2), 0.995f * (l1 + l2));
    const float alpha = std::acos(std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f));
    const float beta = std::acos(std::clamp((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
    const glm::quat thighLocal = rotationBetween(glm::vec3(0, -1, 0), u) * rotX(-alpha);
    const glm::quat shinLocal = rotX(kPi - beta);
    pose.local[size_t(thigh)] = thighLocal;
    pose.local[size_t(shin)] = shinLocal;
    // Sole flat, toes along the heading.
    const glm::quat shinWorld = hips * thighLocal * shinLocal;
    pose.local[size_t(foot)] = glm::normalize(glm::inverse(shinWorld) * rotY(m_facing));
}

void ActiveRagdoll::armIk(int side, const glm::vec3& hand, HumanoidPose& pose) const
{
    const int upper = side == 0 ? UpperArmL : UpperArmR, fore = upper + 1;
    const BoneTransform& chest = m_bones[Chest];
    const glm::vec3 shoulder = chest.position + chest.rotation * m_rig.restOffset(upper);
    const float l1 = std::abs(m_rig.restOffset(fore).y);
    const float l2 = 0.36f * m_rig.scale();
    glm::vec3 u = glm::inverse(chest.rotation) * (hand - shoulder);
    float d = glm::length(u);
    if (d < 1e-4f)
        return;
    u /= d;
    d = std::clamp(d, 0.3f * (l1 + l2), 0.99f * (l1 + l2));
    const float alpha = std::acos(std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f));
    const float beta = std::acos(std::clamp((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
    pose.local[size_t(upper)] = rotationBetween(glm::vec3(0, -1, 0), u) * rotX(alpha);
    pose.local[size_t(fore)] = rotX(-(kPi - beta));
}

void ActiveRagdoll::lookForGrab(PhysicsWorld& world, const glm::vec3& heading)
{
    // A few feels a hand's reach out, chest to hip high, ahead and to either
    // side of the way the body's going: the first solid thing found is held.
    const float s = m_rig.scale();
    const BoneTransform& chest = m_bones[Chest];
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), heading));
    const glm::vec3 dirs[] = {heading, glm::normalize(heading + side * 0.8f), glm::normalize(heading - side * 0.8f), side, -side};
    float best = 1e9f;
    for (int arm = 0; arm < 2; ++arm) {
        const glm::vec3 shoulder = chest.position + chest.rotation * m_rig.restOffset(arm == 0 ? UpperArmL : UpperArmR);
        for (const glm::vec3& d : dirs) {
            for (float h : {0.0f, -0.35f}) {
                const glm::vec3 from = shoulder + glm::vec3(0.0f, h * s, 0.0f);
                if (from.y - m_groundY < 0.5f * s)
                    continue;
                const RayHit hit = world.castRay(from, from + d * (0.72f * s));
                if (!hit.hit || hit.normal.y > 0.7f)
                    continue; // nothing there, or only floor
                const float dist = glm::length(hit.point - shoulder);
                // The hand on the side it's on (a left-side rail with the left hand).
                const float facingSide = glm::dot(hit.point - chest.position, chest.rotation * glm::vec3(1, 0, 0));
                if ((arm == 0) != (facingSide > 0.0f) && std::abs(facingSide) > 0.1f * s)
                    continue;
                if (dist < best) {
                    best = dist;
                    m_grab = hit.point + hit.normal * (0.03f * s);
                    m_grabNormal = hit.normal;
                    m_grabSide = arm;
                }
            }
        }
    }
    if (best < 1e8f) {
        m_grabTime = 0.0f;
        ++m_grabs;
        static const bool debug = std::getenv("GRAB_DEBUG") != nullptr;
        if (debug)
            std::printf("    [grab] at %.1f %.1f %.1f\n", m_grab.x, m_grab.y, m_grab.z);
    }
}

void ActiveRagdoll::holdGrab(HumanoidPose& pose, float dt, float strength)
{
    m_grabTime += dt;
    const float s = m_rig.scale(), mass = m_rig.mass();
    const BoneTransform& chest = m_bones[Chest];
    const glm::vec3 shoulder = chest.position + chest.rotation * m_rig.restOffset(m_grabSide == 0 ? UpperArmL : UpperArmR);
    const float reach = glm::length(m_grab - shoulder);
    if (m_grabTime > 1.6f || reach > 0.9f * s) {
        m_grabTime = -1.0f; // let go (steady again, or carried out of reach)
        return;
    }
    armIk(m_grabSide, m_grab, pose);
    // The hand on the surface pushes the body back off it and takes some weight:
    // the stumble into it stops, the fall toward it slows.
    const glm::vec3 vel = m_comVel;
    const float into = -glm::dot(vel, m_grabNormal);
    glm::vec3 f(0.0f);
    if (into > 0.0f)
        f += m_grabNormal * (into * mass * 9.0f);
    f.y += mass * kGravity * 0.35f * std::clamp(-vel.y + 0.3f, 0.0f, 1.0f);
    // The arm can only do so much (about half the body's weight).
    const float most = 0.6f * mass * kGravity;
    if (glm::length(f) > most)
        f *= most / glm::length(f);
    m_ragdoll.addForce(Chest, f * strength);
}

void ActiveRagdoll::holdAim(HumanoidPose& pose) const
{
    // The gun arm out straight at the target (elbow just soft).
    const BoneTransform& chest = m_bones[Chest];
    const glm::vec3 shoulder = chest.position + chest.rotation * m_rig.restOffset(UpperArmR);
    const glm::vec3 to = aimAt - shoulder;
    if (glm::length(to) < 0.3f)
        return;
    armIk(1, shoulder + glm::normalize(to) * (0.62f * m_rig.scale()), pose);
}

void ActiveRagdoll::clutchWound(HumanoidPose& pose) const
{
    if (m_woundBone < 0 || m_woundTime > 9.0f)
        return;
    const BoneTransform& t = m_bones[size_t(m_woundBone)];
    glm::vec3 target = t.position + t.rotation * m_woundLocal;
    // Press on it from outside the body.
    const glm::vec3 out = target - m_bones[Spine].position;
    if (glm::length(out) > 1e-3f)
        target += glm::normalize(out) * 0.06f;
    armIk(m_woundHand, target, pose);
}

void ActiveRagdoll::driveMuscles(const HumanoidPose& pose, float legs, float trunk, float arms, float hz)
{
    std::array<float, BoneCount> torque{}, freq{};
    const float body = (m_rig.mass() / 75.0f) * m_rig.scale();
    for (int b = 1; b < BoneCount; ++b) {
        const float f = isLeg(b) ? legs : isArm(b) ? arms : trunk;
        torque[size_t(b)] = kMuscle[size_t(b)] * f * body;
        freq[size_t(b)] = isArm(b) ? hz * 0.8f : hz;
    }
    m_ragdoll.drive(pose, torque, freq);
}

void ActiveRagdoll::planStep(const glm::vec3& capture)
{
    const glm::vec3 left = rotY(m_facing) * glm::vec3(1, 0, 0); // the body's left
    const float s = m_rig.scale();
    const glm::vec3 support = 0.5f * (flat(m_legs[0].anchor) + flat(m_legs[1].anchor));
    glm::vec3 dir = flat(capture) - support;
    const float err = glm::length(dir);
    dir = err > 1e-4f ? dir / err : glm::vec3(0.0f);

    // Each foot's ideal landing spot: a little past the capture point, a hip's width to its side.
    std::array<glm::vec3, 2> want;
    for (int i = 0; i < 2; ++i)
        want[size_t(i)] = flat(capture) + dir * 0.05f + left * ((i == 0 ? 1.0f : -1.0f) * 0.1f * s);
    // Step with the foot that's furthest from where it should be (alternating when close).
    const float d0 = glm::length(flat(m_legs[0].anchor) - want[0]);
    const float d1 = glm::length(flat(m_legs[1].anchor) - want[1]);
    int swing = d0 > d1 ? 0 : 1;
    if (std::abs(d0 - d1) < 0.06f)
        swing = 1 - m_lastSwing;
    Leg& leg = m_legs[size_t(swing)];
    const Leg& stance = m_legs[size_t(1 - swing)];
    glm::vec3 target = want[size_t(swing)];
    // Never cross the other foot.
    const float sideSign = swing == 0 ? 1.0f : -1.0f;
    const float apart = glm::dot(target - flat(stance.anchor), left) * sideSign;
    if (apart < 0.14f * s)
        target += left * sideSign * (0.14f * s - apart);
    // A step can only be so long.
    const glm::vec3 fromStance = target - flat(stance.anchor);
    const float maxStep = 0.8f * s;
    if (glm::length(fromStance) > maxStep)
        target = flat(stance.anchor) + fromStance * (maxStep / glm::length(fromStance));
    target.y = m_footGround[size_t(swing)] + m_rig.restJoint(FootL).y;

    leg.swinging = true;
    leg.planted = false;
    leg.from = leg.anchor;
    leg.to = target;
    leg.t = 0.0f;
    const float speed = glm::length(m_rootVel);
    leg.duration = std::clamp(0.30f - 0.04f * speed, 0.16f, 0.30f);
    m_lastSwing = swing;
}

void ActiveRagdoll::balanceStep(PhysicsWorld& world, float dt)
{
    const float mass = m_rig.mass();
    const float s = m_rig.scale();
    const glm::vec3 upChest = m_bones[Chest].rotation * glm::vec3(0, 1, 0);
    const float tilt = std::acos(std::clamp(upChest.y, -1.0f, 1.0f));
    const glm::vec3 pelvisPos = m_bones[Pelvis].position;
    const float pelvisHeight = pelvisPos.y - m_groundY;

    // The dying: legs give way over a moment.
    float legsLeft = 1.0f;
    if (m_legsGoing) {
        m_dying += dt; // (negative: still staggering before the legs go)
        legsLeft = std::max(0.0f, 1.0f - std::max(m_dying, 0.0f) / 0.45f);
        m_balance = std::min(m_balance, std::max(legsLeft, 0.3f));
    }

    // --- The balance model: where the hips are going ---
    // A point mass over the feet (the target the body follows). The real
    // body's momentum feeds it, so a shove shows up here as a speed the
    // feet must catch.
    const glm::vec3 realVel = flat(m_ragdoll.velocity(Pelvis) * 0.4f + m_comVel * 0.6f);
    m_rootVel += (realVel - m_rootVel) * std::min(1.0f, dt * 9.0f);
    const glm::vec3 drift = flat(pelvisPos) - m_root;
    m_root += drift * std::min(1.0f, dt * 3.0f);
    bool swinging = m_legs[0].swinging || m_legs[1].swinging;
    int planted = 0;
    glm::vec3 support(0.0f);
    for (const Leg& l : m_legs)
        if (l.planted) {
            support += flat(l.anchor);
            ++planted;
        }
    support = planted ? support / float(planted) : m_root;
    // Feet on the ground brake the body (friction); the weight hangs between them.
    if (planted == 2)
        m_rootVel *= std::exp(-dt * 3.2f);
    else if (planted == 1)
        m_rootVel *= std::exp(-dt * 1.0f);
    const glm::vec3 offset = m_root - support;
    if (planted == 2 && glm::length(m_rootVel) < 0.6f)
        m_rootVel -= offset * dt * 8.0f; // settle over the feet
    m_root += m_rootVel * dt;

    const float h = std::max(m_com.y - m_groundY, 0.6f);
    const glm::vec3 capture = m_root + m_rootVel * std::sqrt(h / kGravity);
    const float err = glm::length(capture - support);
    const float speed = glm::length(m_rootVel);

    // --- Reaching for something to hold ---
    if (allowGrabs && m_grabTime < 0.0f && !m_fatal && !m_legsGoing && (m_balance < 0.75f || speed > 0.9f * s) && speed > 0.25f) {
        m_grabLook -= dt;
        if (m_grabLook <= 0.0f) {
            m_grabLook = 0.08f;
            lookForGrab(world, glm::normalize(m_rootVel));
        }
    }
    if (m_grabTime >= 0.0f) {
        // Held on: the weight stops running away and the balance comes back.
        m_rootVel -= m_grabNormal * std::min(0.0f, glm::dot(m_rootVel, m_grabNormal)) * std::min(1.0f, dt * 12.0f);
        m_rootVel *= std::exp(-dt * 2.5f);
        m_balance = std::min(1.0f, m_balance + dt * 0.9f);
    }

    // --- Losing it? ---
    m_balance = std::min(1.0f, m_balance + dt * (m_shaken > 0.3f ? 0.1f : 0.3f));
    if (speed > 1.6f * s)
        m_balance -= dt * (speed - 1.6f * s) * 0.9f; // stumbling too fast to keep up
    if (glm::length(drift) > 0.35f)
        m_balance -= dt * 2.0f; // the body's been stopped or dragged away from its feet
    if (m_balance <= 0.0f || tilt > 1.0f || pelvisHeight < 0.5f * s || (m_legsGoing && m_dying > 0.6f)) {
        m_mode = Mode::Falling;
        m_fallTime = 0.0f;
        if (glm::length(flat(m_comVel)) > 0.2f)
            m_fallDir = glm::normalize(flat(m_comVel));
        return;
    }

    // --- Feet: step to catch the weight ---
    const float threshold = 0.10f * s;
    if (!swinging && err > threshold && !(m_legsGoing && m_dying > 0.0f)) {
        planStep(capture);
        swinging = true;
    }
    float dip = 0.0f;
    std::array<glm::vec3, 2> ankles;
    for (int side = 0; side < 2; ++side) {
        Leg& leg = m_legs[size_t(side)];
        glm::vec3 ankle = leg.anchor;
        if (leg.swinging) {
            // Re-aim at the moving capture point while the foot is still up.
            if (leg.t < 0.55f) {
                const glm::vec3 left = rotY(m_facing) * glm::vec3(1, 0, 0);
                glm::vec3 want = capture + left * ((side == 0 ? 1.0f : -1.0f) * 0.1f * s);
                const glm::vec3 fromStance = want - flat(m_legs[size_t(1 - side)].anchor);
                if (glm::length(fromStance) > 0.8f * s)
                    want = flat(m_legs[size_t(1 - side)].anchor) + fromStance * (0.8f * s / glm::length(fromStance));
                want.y = leg.to.y;
                leg.to = glm::mix(leg.to, want, std::min(1.0f, dt * 5.0f));
            }
            leg.t += dt / leg.duration;
            const float t = smooth01(leg.t);
            ankle = glm::mix(leg.from, leg.to, t);
            ankle.y += std::sin(std::min(leg.t, 1.0f) * kPi) * (0.08f + 0.03f * speed) * s;
            dip = std::max(dip, std::sin(std::min(leg.t, 1.0f) * kPi));
            if (leg.t >= 1.0f) {
                leg.swinging = false;
                leg.planted = true;
                leg.anchor = leg.to;
                ++m_steps;
            }
        }
        ankles[size_t(side)] = ankle;
    }

    // --- The target body ---
    // Hips over the balance point, a touch lower (knees soft) while stepping;
    // leaning into the way it's being carried.
    const glm::vec3 lean = m_rootVel * 0.10f;
    const glm::vec3 leanAxis = glm::cross(glm::vec3(0, 1, 0), lean);
    const float leanAngle = std::min(glm::length(lean), 0.35f);
    const glm::quat leanRot = glm::length(leanAxis) > 1e-5f ? glm::angleAxis(leanAngle, glm::normalize(leanAxis))
                                                            : glm::quat(1, 0, 0, 0);
    m_targetHips = glm::normalize(leanRot * rotY(m_facing) * m_stance.local[Pelvis]);
    const float stand = m_rig.restJoint(Pelvis).y * (0.965f - 0.035f * dip - 0.04f * (1.0f - m_balance));
    m_targetPelvis = glm::vec3(m_root.x, m_groundY + stand, m_root.z);

    HumanoidPose pose = m_stance;
    for (int side = 0; side < 2; ++side)
        legIk(side, ankles[size_t(side)], pose);

    // --- Arms: thrown out to the sides while shaken ---
    m_shaken = std::max(0.0f, m_shaken - dt * 0.5f);
    const float flailing = smooth01(std::max(m_shaken, std::min(speed / 2.0f, 1.0f) * 0.6f) * 1.4f);
    if (flailing > 0.02f) {
        const float t = m_time * 7.0f + float(m_seed % 13u);
        HumanoidPose flail = pose;
        flail.local[UpperArmL] = rotZ(0.75f + 0.45f * std::sin(t)) * rotX(-0.4f + 0.5f * std::sin(t * 0.7f + 1.0f));
        flail.local[UpperArmR] = rotZ(-0.75f - 0.45f * std::sin(t + 2.0f)) * rotX(-0.4f + 0.5f * std::sin(t * 0.8f));
        flail.local[ForeArmL] = rotX(-0.7f - 0.3f * std::sin(t * 1.3f));
        flail.local[ForeArmR] = rotX(-0.7f - 0.3f * std::sin(t * 1.1f));
        for (int b : {UpperArmL, UpperArmR, ForeArmL, ForeArmR})
            pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], flail.local[size_t(b)], flailing);
    }
    clutchWound(pose);
    if (m_grabTime >= 0.0f)
        holdGrab(pose, dt, 1.0f);
    if (aiming && !(m_grabTime >= 0.0f && m_grabSide == 1))
        holdAim(pose);

    // Muscles follow the target pose; the trunk a little loose so hits whip it.
    driveMuscles(pose, 0.8f * legsLeft, 0.75f, aiming ? 0.85f : 0.55f, 10.0f);

    // --- Holding the body up and where its balance is ---
    // (Stands in for what the legs, feet and core do together. It weakens as
    // the balance goes, and the body sags and falls for real.)
    const float hold = std::clamp(m_balance * 1.5f, 0.0f, 1.0f) * legsLeft;
    if (hold > 0.0f) {
        const glm::vec3 pv = m_ragdoll.velocity(Pelvis);
        const glm::vec3 wantV(m_rootVel.x, 0.0f, m_rootVel.z);
        glm::vec3 force = (m_targetPelvis - pelvisPos) * (mass * 260.0f) + (wantV - pv) * (mass * 24.0f);
        force.y += mass * kGravity; // the legs carry the weight
        const float most = 2.5f * mass * kGravity;
        if (glm::length(force) > most)
            force *= most / glm::length(force);
        m_ragdoll.addForce(Pelvis, force * hold);
        // Orientation of the hips and chest.
        auto orient = [&](int b, const glm::quat& want, float k, float c) {
            glm::quat d = want * glm::inverse(m_bones[size_t(b)].rotation);
            if (d.w < 0.0f)
                d = -d;
            const float angle = 2.0f * std::acos(std::clamp(d.w, -1.0f, 1.0f));
            glm::vec3 axis(d.x, d.y, d.z);
            const float len = glm::length(axis);
            const glm::vec3 rot = len > 1e-6f ? axis / len * angle : glm::vec3(0.0f);
            const glm::vec3 torque = rot * k - m_ragdoll.angularVelocity(b) * c;
            m_ragdoll.addTorque(b, torque * hold * (mass / 75.0f) * s);
        };
        orient(Pelvis, m_targetHips, 900.0f, 90.0f);
        const glm::quat chestWant = m_targetHips * m_stance.local[Spine] * m_stance.local[Chest];
        orient(Chest, chestWant, 500.0f, 50.0f);
    }

    static const bool debugPrints = std::getenv("RAGDOLL_DEBUG") != nullptr; // per-quarter-second balance trace
    if (debugPrints && std::fmod(m_time, 0.25f) < dt)
        std::printf("    t %.2f bal %.2f tilt %.0f root-sup (%.2f %.2f) cp-sup %.2f v (%.2f %.2f) drift %.2f h %.2f planted %d%d steps %d\n",
                    double(m_time), double(m_balance), double(glm::degrees(tilt)), double(offset.x), double(offset.z),
                    double(err), double(m_rootVel.x), double(m_rootVel.z), double(glm::length(drift)),
                    double(pelvisHeight), int(m_legs[0].planted), int(m_legs[1].planted), m_steps);

    // --- Steady again? ---
    const bool steady = !swinging && err < threshold && speed < 0.25f && tilt < 0.3f && m_balance > 0.45f &&
                        !m_legsGoing;
    m_calm = steady ? m_calm + dt : 0.0f;
}

void ActiveRagdoll::fallStep(PhysicsWorld& world, float dt)
{
    m_fallTime += dt;
    // Going over: a last grab for anything in reach the way he's falling.
    if (allowGrabs && m_grabTime < 0.0f && !m_fatal && m_fallTime < 0.45f && m_com.y - m_groundY > 0.6f * m_rig.scale()) {
        m_grabLook -= dt;
        if (m_grabLook <= 0.0f) {
            m_grabLook = 0.05f;
            lookForGrab(world, m_fallDir);
        }
    }
    const bool dead = m_fatal;
    HumanoidPose pose = bracePose(m_time);
    if (!dead) {
        // Hands out toward the ground the body is falling to. An arm on the
        // far side (it can't reach), or once the shoulders are down, goes slack.
        const float s = m_rig.scale();
        for (int side = 0; side < 2; ++side) {
            const int upper = side == 0 ? UpperArmL : UpperArmR;
            const BoneTransform& chest = m_bones[Chest];
            const glm::vec3 shoulder = chest.position + chest.rotation * m_rig.restOffset(upper);
            const float toward = glm::dot(flat(shoulder - chest.position), m_fallDir);
            if (shoulder.y - m_groundY < 0.35f * s || toward < -0.06f * s) {
                pose.local[size_t(upper)] = rotZ(side == 0 ? 0.35f : -0.35f) * rotX(-0.35f);
                pose.local[size_t(upper + 1)] = rotX(-0.5f);
                continue;
            }
            const glm::vec3 left = rotY(m_facing) * glm::vec3(1, 0, 0);
            glm::vec3 hand = shoulder + m_fallDir * 0.45f + left * ((side == 0 ? 1.0f : -1.0f) * 0.12f);
            hand.y = std::max(m_groundY + 0.05f, shoulder.y - 0.75f);
            armIk(side, hand, pose);
        }
        if (m_woundTime < 2.0f)
            clutchWound(pose); // still holding it
        // Going over with a hand on something: hang on a moment, it slows the fall.
        if (m_grabTime >= 0.0f && m_fallTime < 1.2f) {
            holdGrab(pose, dt, 1.0f - 0.6f * m_fallTime / 1.2f);
            // Caught it: hips still up, the lurch stopped. Feet back under him, he's on his feet again.
            const float hips = m_bones[Pelvis].position.y - m_groundY;
            if (m_grabTime >= 0.0f && m_fallTime > 0.25f && hips > 0.68f * m_rig.restJoint(Pelvis).y && glm::length(m_comVel) < 0.9f) {
                m_mode = Mode::Balancing;
                m_balance = 0.35f;
                m_root = flat(m_bones[Pelvis].position);
                m_rootVel = glm::vec3(0.0f);
                for (int side = 0; side < 2; ++side) {
                    Leg& leg = m_legs[size_t(side)];
                    leg.swinging = false;
                    leg.planted = true;
                    leg.anchor = m_bones[size_t(side == 0 ? FootL : FootR)].position;
                    leg.anchor.y = m_footGround[size_t(side)] + m_rig.restJoint(FootL).y;
                }
                m_calm = 0.0f;
                return;
            }
        } else {
            m_grabTime = -1.0f;
        }
    }
    // Strong reflexes first, letting go as they land.
    const float reflex = dead ? 0.12f * std::max(0.0f, 1.0f - m_fallTime) : 0.85f - 0.4f * smooth01(m_fallTime / 1.5f);
    // Arms stiff while there's a fall to catch, loose once the body's down.
    const float height = std::clamp((m_com.y - m_groundY) / (0.6f * m_rig.scale()), 0.25f, 1.0f);
    if (aiming && !dead && !(m_grabTime >= 0.0f && m_grabSide == 1))
        holdAim(pose); // the gun arm stays up through the fall
    driveMuscles(pose, reflex * 0.45f, reflex * 0.6f, aiming && !dead ? std::max(reflex * height, 0.7f) : reflex * height, 8.0f);

    const float low = m_com.y - m_groundY;
    const float speed = glm::length(m_comVel);
    if ((low < 0.45f * m_rig.scale() && speed < 1.6f) || m_fallTime > 4.0f) {
        m_mode = dead ? Mode::Dead : Mode::Down;
        m_downTime = 0.0f;
        m_still = 0.0f;
        if (dead)
            m_ragdoll.goLimp();
    }
}

void ActiveRagdoll::downStep(float dt)
{
    m_downTime += dt;
    m_still = m_ragdoll.speed() < 0.35f ? m_still + dt : 0.0f;
    // Lying hurt: knees drawn up a little, a hand on the wound, breathing hard.
    HumanoidPose pose;
    const float breathe = 0.05f * std::sin(m_time * 3.2f);
    const float curl = m_woundBone >= 0 ? 0.6f : 0.25f;
    pose.local[ThighL] = rotX(-0.5f * curl - 0.1f);
    pose.local[ThighR] = rotX(-0.8f * curl);
    pose.local[ShinL] = rotX(0.9f * curl + 0.1f);
    pose.local[ShinR] = rotX(1.2f * curl);
    pose.local[Spine] = rotX(0.15f * curl + breathe);
    pose.local[Chest] = rotX(0.1f + breathe);
    pose.local[Head] = rotX(0.25f);
    pose.local[UpperArmL] = rotZ(0.3f) * rotX(-0.3f);
    pose.local[UpperArmR] = rotZ(-0.3f) * rotX(-0.3f);
    pose.local[ForeArmL] = rotX(-0.8f);
    pose.local[ForeArmR] = rotX(-0.8f);
    clutchWound(pose);
    const float tone = std::max(0.05f, 0.22f - 0.05f * m_downTime);
    if (aiming) {
        // On his back with the gun still up: head lifted to see, the arm out at them.
        pose.local[Head] = rotX(0.5f);
        pose.local[Chest] = rotX(0.25f + breathe);
        holdAim(pose);
        driveMuscles(pose, tone * 0.5f, std::max(tone, 0.45f), 0.75f, 6.0f);
        return;
    }
    driveMuscles(pose, tone * 0.5f, tone, tone * 1.6f, 4.0f);
}

void ActiveRagdoll::step(PhysicsWorld& world, float dt)
{
    if (m_mode == Mode::Off || !m_ragdoll.active())
        return;
    m_time += dt;
    m_woundTime += dt;
    readBody(world);
    switch (m_mode) {
    case Mode::Balancing: balanceStep(world, dt); break;
    case Mode::Falling: fallStep(world, dt); break;
    case Mode::Down:
        if (m_fatal) {
            m_mode = Mode::Dead;
            m_ragdoll.goLimp();
        } else {
            downStep(dt);
        }
        break;
    case Mode::Dead:
    case Mode::Off: break;
    }
}

} // namespace sandbox::motion
