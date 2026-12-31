#include "Player.h"

#include "motion/ClimbAboard.h"
#include "Cars.h"
#include "motion/Activities.h"
#include "stealth/StealthPoses.h"

#include <cstdlib>
#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kStrideHeight = 1.78f; // the height of the rig the captured strides fit (HumanoidRig)

// Movement, tuned to feel like a person rather than a floating camera.
constexpr float kWalkSpeed = 1.5f;     // m/s, a stroll
constexpr float kJogSpeed = 3.6f;      // default pace
constexpr float kSprintSpeed = 6.8f;   // flat out
constexpr float kGroundAccel = 13.0f;  // m/s² speeding up
constexpr float kGroundBrake = 18.0f;  // m/s² slowing down
constexpr float kAirControl = 2.5f;    // m/s² of steering in the air
constexpr float kJumpSpeed = 4.3f;     // m/s up: about a 0.9 m jump
constexpr float kAimTurnRate = 22.0f;  // snappier while aiming
constexpr float kAimMoveSpeed = 2.4f;  // m/s with a weapon raised
constexpr float kSneakSpeed = 1.6f;    // m/s crouched (sneaking)
constexpr float kSneakSlow = 0.85f;    // crouched and creeping (walk key held)

// Ragdoll triggers.
constexpr float kHardLanding = 10.0f;  // m/s downward on landing: a ~5 m drop knocks you down
constexpr float kFreeFall = 15.0f;     // m/s downward in the air: you're tumbling (an ~11 m fall)
constexpr float kHeavyHit = 110.0f;    // kg·m/s from something hitting you (a 20 kg crate at 5.5 m/s)

glm::quat yawRotation(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

float wrapAngle(float a)
{
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

glm::vec3 moveToward(const glm::vec3& from, const glm::vec3& to, float maxStep)
{
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    return len <= maxStep || len < 1e-6f ? to : from + d * (maxStep / len);
}

float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

} // namespace

Player::Player(PhysicsWorld& world, const HumanoidRig& rig, const glm::vec3& feet, float yaw)
    : m_world(world), m_rig(rig),
      m_controller(world, CharacterSettings{.height = rig.height(), .mass = rig.mass()}, feet),
      m_ragdoll(world, rig), m_active(m_ragdoll), m_yaw(yaw)
{
    // Teo keeps his feet better than anyone on the street, and gets up under fire.
    m_active.setToughness(1.8f);
    m_active.setHitsKeepDown(false);
    m_rig.poseToWorld(locomotionPose(m_loco), feet, yawRotation(m_yaw), m_bones);
}

const char* Player::stateName() const
{
    switch (m_state) {
    case State::OnFoot: return m_controller.onGround() ? "on foot" : "in the air";
    case State::Ragdoll: return "ragdoll";
    case State::GettingUp: return "getting up";
    case State::InCar: return "driving";
    case State::Hidden: return "hiding";
    case State::Swimming: return m_swim.under ? "under water" : "swimming";
    case State::Climbing: return "climbing aboard";
    }
    return "";
}

glm::vec3 Player::feet() const
{
    if (m_state == State::Ragdoll || m_state == State::InCar || m_state == State::Climbing)
        return m_bones[Pelvis].position - glm::vec3(0.0f, m_rig.restJoint(Pelvis).y, 0.0f);
    if (m_state == State::Hidden)
        return m_hideSpot;
    return m_controller.position();
}

glm::vec3 Player::velocity() const
{
    if (m_state == State::Swimming)
        return m_swim.velocity;
    return m_state == State::Ragdoll ? m_ragdoll.velocity(Pelvis) : m_controller.velocity();
}

glm::vec3 Player::focus() const
{
    if (m_state == State::OnFoot)
        return m_controller.position() + glm::vec3(0.0f, m_rig.height() * (0.82f - 0.22f * m_crouchBlend), 0.0f);
    if (m_state == State::Hidden)
        return m_hideSpot + glm::vec3(0.0f, 1.1f, 0.0f);
    if (m_state == State::Swimming)
        return m_swim.chest + glm::vec3(0.0f, 0.3f, 0.0f);
    return m_bones[Pelvis].position + glm::vec3(0.0f, 0.4f, 0.0f);
}

void Player::teleport(const glm::vec3& feet, float yaw)
{
    m_ragdoll.deactivate();
    m_state = State::OnFoot;
    m_yaw = yaw;
    m_horizontalVelocity = glm::vec3(0.0f);
    m_carried = glm::vec3(0.0f);
    m_fallSpeed = 0.0f;
    m_controller.teleport(feet);
    m_rig.poseToWorld(locomotionPose(m_loco), feet, yawRotation(m_yaw), m_bones);
}

void Player::teleportMoving(const glm::vec3& feet, float yaw, const glm::vec3& velocity)
{
    teleport(feet, yaw);
    m_controller.setVelocity(velocity);
    m_carried = {velocity.x, 0.0f, velocity.z};
}

void Player::knockDown(const glm::vec3& push)
{
    if (m_state != State::Ragdoll) {
        startRagdoll(velocity() + push);
        return;
    }
    for (int b = 0; b < BoneCount; ++b)
        m_ragdoll.addImpulse(b, push * humanoidBone(b).mass * (m_rig.mass() / 75.0f));
    if (m_active.mode() == motion::ActiveRagdoll::Mode::Balancing) {
        motion::Hit h;
        h.kind = motion::Hit::Kind::Vehicle; // no catching that
        m_active.hit(h);
    }
    m_stateTime = std::min(m_stateTime, 0.5f); // brace again
    m_stillTime = 0.0f;
}

void Player::stagger(const motion::Hit& hit)
{
    if (m_state == State::InCar || m_state == State::Hidden)
        return;
    if (hit.kind == motion::Hit::Kind::Blow && hitMarks.size() < 16)
        hitMarks.push_back({hit.point, hit.bone, false, std::max(hit.severity, 0.35f)});
    if (m_state != State::Ragdoll)
        startStagger();
    m_active.hit(hit);
}

bool Player::shot(const motion::Hit& hit, bool knocks)
{
    using Mode = motion::ActiveRagdoll::Mode;
    if (m_state == State::InCar || m_state == State::Hidden)
        return false;
    m_flinch = 0.35f;
    if (hitMarks.size() < 16)
        hitMarks.push_back({hit.point, hit.bone, true, std::max(hit.severity, 0.4f)});
    if (m_state == State::Ragdoll) {
        // Already reeling: it shakes him (a balance he may still catch). Down
        // or falling: the body jerks, but it doesn't keep him on the ground.
        motion::Hit h = hit;
        if (m_active.mode() != Mode::Balancing || m_staggerGuard > 0.0f)
            h.severity = 0.0f, h.impulse *= 0.3f;
        if (m_active.mode() == Mode::Balancing && m_staggerGuard > 0.0f)
            h.impulse = glm::vec3(0.0f); // a flinch only: no stacking up into a fall
        m_active.hit(h);
        return false;
    }
    if (m_state == State::GettingUp || !knocks || m_staggerGuard > 0.0f)
        return false; // flinches and keeps going
    m_staggerGuard = 2.5f;
    stagger(hit);
    return true;
}

void Player::holdWeaponThrough(const HumanoidPose& standing)
{
    // Thrown off balance or knocked down with a weapon: it's held low and in, not aimed (a launcher at the
    // hip, a rifle across the body), so the arms can't swing it round to the sky or the ground (the 12 m
    // RPG blast stood the tube on end). The active ragdoll keeps these arms; CombatView turns the gun in
    // the hand to match. REDLINE_OLD_STAGGER_ARMS = the old way.
    staggerCarry = false;
    static const bool oldCarry = std::getenv("REDLINE_OLD_STAGGER_ARMS") != nullptr;
    const combat::HoldStyle style = weaponHold.style;
    if (oldCarry || style == combat::HoldStyle::Empty || style == combat::HoldStyle::Throw)
        return;
    combat::WeaponHold carry = weaponHold;
    carry.aiming = false;
    carry.swing = carry.reload = -1.0f;
    carry.kick = 0.0f;
    HumanoidPose held = standing;
    combat::applyWeaponHold(held, carry, m_rig);
    if (!carry.posed)
        return;
    // (pulled in: the upper arms a little closer to the sides than the walking carry)
    for (int b : {int(UpperArmL), int(UpperArmR)})
        held.local[size_t(b)] = glm::slerp(held.local[size_t(b)], standing.local[size_t(b)], 0.2f);
    std::array<BoneTransform, BoneCount> model;
    m_rig.poseToWorld(held, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), model);
    const glm::vec3 f = glm::normalize(carry.forwardModel);
    const glm::vec3 side = glm::normalize(glm::cross(carry.upModel, f));
    const glm::vec3 u = glm::cross(f, side);
    staggerGunInFore = glm::normalize(glm::inverse(model[ForeArmR].rotation) * glm::quat_cast(glm::mat3(side, u, f)));
    staggerCarry = true;
    const bool both = style == combat::HoldStyle::LongGun || style == combat::HoldStyle::Launcher || style == combat::HoldStyle::Bow;
    m_active.holdArms(held, both);
}

void Player::startStagger()
{
    m_ragdoll.activate(m_bones, velocity());
    m_controller.park(m_controller.position());
    LocomotionState still = m_loco;
    still.speed = 0.0f;
    still.grounded = true;
    HumanoidPose stance = locomotionPose(still);
    m_active.start(m_yaw, stance, 0x5EEDu);
    holdWeaponThrough(stance);
    m_state = State::Ragdoll;
    m_stateTime = 0.0f;
    m_stillTime = 0.0f;
    m_wantsUp = false;
    m_fallSpeed = 0.0f;
}

void Player::recoverFromStagger()
{
    m_ragdoll.read(m_bones);
    const glm::vec3 pelvis = m_bones[Pelvis].position;
    glm::vec3 feet = pelvis - glm::vec3(0.0f, m_rig.restJoint(Pelvis).y, 0.0f);
    const RayHit hit = m_world.castRay(pelvis + glm::vec3(0, 0.3f, 0), pelvis - glm::vec3(0, 2.0f, 0), false);
    if (hit.hit)
        feet = hit.point + glm::vec3(0.0f, 0.02f, 0.0f);
    m_blendFrom = m_bones;
    m_recoverBlend = 0.0f;
    m_yaw = m_active.facing();
    m_active.stop();
    m_ragdoll.deactivate();
    m_controller.teleport(feet);
    m_horizontalVelocity = glm::vec3(0.0f);
    m_state = State::OnFoot;
    m_stateTime = 0.0f;
    redline::log::info("Caught their balance");
}

void Player::hide(const glm::vec3& spot, float yaw)
{
    if (m_state == State::Ragdoll) {
        m_active.stop();
        m_ragdoll.deactivate();
    }
    m_controller.park(m_controller.position());
    m_state = State::Hidden;
    m_stateTime = 0.0f;
    m_hideSpot = spot;
    m_yaw = yaw;
    m_horizontalVelocity = glm::vec3(0.0f);
    m_takedown = 0.0f;
}

void Player::unhide(const glm::vec3& feet, float yaw)
{
    teleport(feet, yaw);
    m_crouched = true; // climb out low
    m_crouchBlend = 1.0f;
}

void Player::startTakedown(float yaw, float seconds)
{
    if (m_state != State::OnFoot)
        return;
    m_yaw = yaw;
    m_takedown = m_takedownLength = std::max(seconds, 0.1f);
    m_horizontalVelocity = glm::vec3(0.0f);
}

void Player::step(const PlayerInput& input, float dt)
{
    if (m_state != State::OnFoot)
        weaponHold.posed = false; // limp, getting up or sitting: the hands aren't holding a pose
    if (m_state != State::OnFoot)
        gearHold.posed = false;
    m_time += dt;
    m_stateTime += dt;
    m_flinch = std::max(0.0f, m_flinch - dt);
    if (m_state == State::OnFoot)
        m_staggerGuard = std::max(0.0f, m_staggerGuard - dt); // (counts once he's back on his feet)
    switch (m_state) {
    case State::OnFoot: stepOnFoot(input, dt); break;
    case State::Ragdoll: stepRagdoll(input, dt); break;
    case State::GettingUp: stepGettingUp(dt); break;
    case State::InCar: break; // sitIn() places the body
    case State::Hidden: break; // out of sight: nothing moves
    case State::Swimming: stepSwimming(input, dt); break;
    case State::Climbing: stepClimbing(dt); break;
    }
}

void Player::afterPhysics()
{
    if (m_state == State::Ragdoll)
        m_ragdoll.read(m_bones);
}

void Player::carry(const glm::mat4& move, float yaw)
{
    if (m_state != State::OnFoot && m_state != State::GettingUp)
        return;
    m_controller.shift(glm::vec3(move * glm::vec4(m_controller.position(), 1.0f)));
    m_yaw = wrapAngle(m_yaw + yaw);
    const glm::quat turn = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    m_horizontalVelocity = turn * m_horizontalVelocity;
    // The body drawn where he's been carried to (its pose was set before the move).
    const glm::quat r = glm::quat_cast(glm::mat3(move));
    for (redline::physics::BoneTransform& b : m_bones) {
        b.position = glm::vec3(move * glm::vec4(b.position, 1.0f));
        b.rotation = glm::normalize(r * b.rotation);
    }
}

void Player::enterCar()
{
    if (m_state == State::Ragdoll)
        m_ragdoll.deactivate();
    m_controller.park(m_controller.position());
    m_state = State::InCar;
    m_stateTime = 0.0f;
    m_horizontalVelocity = glm::vec3(0.0f);
    m_fallSpeed = 0.0f;
}

void Player::placeSeated(const glm::vec3& hips, const glm::quat& rotation, const redline::physics::HumanoidPose* pose)
{
    // poseToWorld stands the body on its feet, so put the feet where the hips land in the seat.
    const glm::vec3 feet = hips - rotation * m_rig.restJoint(Pelvis);
    m_rig.poseToWorld(pose ? *pose : seatedPose(), feet, rotation, m_bones);
}

void Player::sitIn(const glm::vec3& hips, const glm::quat& carRotation)
{
    if (m_state != State::InCar)
        return;
    placeSeated(hips, carRotation);
    // Keep the capsule near the car (it's out of the way, below the street).
    m_controller.park(hips);
}

void Player::sitIn(const glm::vec3& hips, const glm::quat& carRotation, const redline::physics::HumanoidPose& pose)
{
    if (m_state != State::InCar)
        return;
    placeSeated(hips, carRotation, &pose);
    m_controller.park(hips);
}

float Player::hipHeight() const { return m_rig.restJoint(Pelvis).y; }

void Player::holdPose(const redline::physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& rotation)
{
    if (m_state != State::InCar)
        return;
    m_rig.poseToWorld(pose, feet, rotation, m_bones);
    m_controller.park(feet);
}

namespace {

// Two-bone reach: from `root` toward `target` with bones `a` and `b` long, the middle joint bending
// toward `pole`. Returns the middle joint (elbow or knee); the reach is cut short if it can't make it.
glm::vec3 twoBone(const glm::vec3& root, glm::vec3& target, float a, float b, const glm::vec3& pole)
{
    glm::vec3 d = target - root;
    float len = glm::length(d);
    const float reach = (a + b) * 0.999f;
    if (len > reach) {
        target = root + d * (reach / len);
        d = target - root;
        len = reach;
    }
    len = std::max(len, std::abs(a - b) + 1e-3f);
    const glm::vec3 dir = d / len;
    // Law of cosines: how far along the line and how far out toward the pole the middle joint is.
    const float x = (a * a - b * b + len * len) / (2.0f * len);
    const float h = std::sqrt(std::max(a * a - x * x, 0.0f));
    glm::vec3 side = pole - dir * glm::dot(pole, dir);
    if (glm::dot(side, side) < 1e-8f)
        side = glm::vec3(0, 1, 0) - dir * dir.y;
    side = glm::normalize(side);
    return root + dir * x + side * h;
}

// The rotation that turns the bone's rest direction (under `facing`) to point along `dir`, keeping
// the facing's twist.
glm::quat aim(const glm::quat& facing, const glm::vec3& restDir, const glm::vec3& dir)
{
    const glm::vec3 from = glm::normalize(facing * restDir), to = glm::normalize(dir);
    const float c = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
    glm::vec3 axis = glm::cross(from, to);
    const float s = glm::length(axis);
    if (s < 1e-6f)
        return c > 0.0f ? facing : glm::angleAxis(3.14159265f, glm::vec3(1, 0, 0)) * facing;
    return glm::angleAxis(std::atan2(s, c), axis / s) * facing;
}

} // namespace

void Player::rideBike(const BikeRide& r)
{
    using namespace redline::physics;
    if (m_state != State::InCar)
        return;
    // The upper body: seated, tipped forward from the hips toward the bars, head up to see the road.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0};
    const float seatedTip = glm::radians(18.0f + 42.0f * r.crouch + 12.0f * r.standing);
    const float tip = seatedTip + (glm::radians(4.0f + 26.0f * r.crouch) - seatedTip) * r.upright;
    p.local[Pelvis] = glm::angleAxis(r.hipTip, X);
    p.local[Spine] = glm::angleAxis(tip * 0.55f, X);
    p.local[Chest] = glm::angleAxis(tip * 0.45f, X);
    p.local[Head] = glm::angleAxis(-tip * 0.85f, X) * glm::angleAxis(glm::clamp(r.lookYaw, -1.1f, 1.1f), Y);
    const glm::vec3 hips = r.hips + r.rotation * glm::vec3(0.0f, 0.12f * r.standing, 0.0f);
    const glm::vec3 feet = hips - r.rotation * m_rig.restJoint(Pelvis);
    m_rig.poseToWorld(p, feet, r.rotation, m_bones);

    const glm::vec3 fwd = r.rotation * glm::vec3(0, 0, 1), left = r.rotation * glm::vec3(1, 0, 0), up = r.rotation * glm::vec3(0, 1, 0);
    const float s = m_rig.scale();
    // Arms: shoulder to the grip, elbows out and back a little.
    auto arm = [&](int upper, int fore, glm::vec3 hand, float side) {
        const glm::vec3 shoulder = m_bones[size_t(upper)].position;
        const float a = 0.259f * s, b = 0.36f * s; // upper arm; forearm to the middle of the palm
        const glm::vec3 elbow = twoBone(shoulder, hand, a, b, -fwd * 0.6f + left * (side * 0.8f) - up * 0.3f);
        m_bones[size_t(upper)].rotation = aim(r.rotation, glm::vec3(0, -1, 0), elbow - shoulder);
        m_bones[size_t(fore)].position = elbow;
        m_bones[size_t(fore)].rotation = aim(r.rotation, glm::vec3(0, -1, 0), hand - elbow);
    };
    arm(UpperArmL, ForeArmL, r.handL, 1.0f);
    arm(UpperArmR, ForeArmR, r.handR, -1.0f);
    // Legs: hip to the ankle over the pedal, knees forward and a touch out; feet flat on the pedals.
    auto leg = [&](int thigh, int shin, int foot, glm::vec3 pedal, float side) {
        const glm::vec3 hip = m_bones[size_t(thigh)].position;
        // The ball of the foot sits on the pedal: the ankle is above it and a little behind.
        glm::vec3 ankle = pedal + up * (0.075f * s) - fwd * (0.06f * s);
        const float a = 0.438f * s, b = 0.443f * s;
        const glm::vec3 knee = twoBone(hip, ankle, a, b, fwd + left * (side * 0.15f));
        m_bones[size_t(thigh)].rotation = aim(r.rotation, glm::vec3(0, -1, 0), knee - hip);
        m_bones[size_t(shin)].position = knee;
        m_bones[size_t(shin)].rotation = aim(r.rotation, glm::vec3(0, -1, 0), ankle - knee);
        m_bones[size_t(foot)].position = ankle;
        m_bones[size_t(foot)].rotation = glm::angleAxis(glm::radians(8.0f), left) * r.rotation;
    };
    leg(ThighL, ShinL, FootL, r.footL, 1.0f);
    leg(ThighR, ShinR, FootR, r.footR, -1.0f);
    m_controller.park(r.hips);
}

void Player::placePosed(const redline::physics::HumanoidPose& pose, const glm::vec3& pelvis, const glm::quat& rotation)
{
    if (m_state != State::InCar)
        return;
    m_rig.poseToWorld(pose, pelvis - rotation * m_rig.restJoint(Pelvis), rotation, m_bones);
    m_controller.park(pelvis);
}

void Player::exitCar(const glm::vec3& feet, float yaw, const glm::vec3& carVelocity, bool easeFromPose)
{
    m_yaw = yaw;
    if (glm::length(carVelocity) > 7.0f) {
        // Bailing out at speed: roll away from the car.
        placeSeated(feet + glm::vec3(0.0f, 0.55f, 0.0f), yawRotation(yaw));
        const glm::vec3 side(std::cos(yaw), 0.0f, -std::sin(yaw));
        m_state = State::OnFoot;
        startRagdoll(carVelocity * 0.85f + side * 2.0f + glm::vec3(0.0f, 1.0f, 0.0f));
        return;
    }
    m_loco = LocomotionState{}; // stood still (not mid-stride from whenever he last walked)
    m_loco.time = m_time;
    const auto from = m_bones;
    teleport(feet, yaw);
    if (easeFromPose) { // (out of the getting-out pose, not a snap to standing)
        m_blendFrom = from;
        m_recoverBlend = 0.0f;
        m_bones = from;
    }
}

void Player::ejectFromCar(const glm::vec3& hips, const glm::quat& carRotation, const glm::vec3& velocity)
{
    placeSeated(hips, carRotation);
    m_state = State::OnFoot;
    redline::log::info("Thrown through the windscreen");
    startRagdoll(velocity);
}

namespace {

// Swimming (water milestone 5): treading water upright (pace 0) to a flat-out
// front crawl (pace 1). `stroke` turns the arms over. The body's lie (how
// far it tips forward) is given separately to poseToWorld.
redline::physics::HumanoidPose swimPose(float stroke, float pace, float time)
{
    using namespace redline::physics;
    HumanoidPose p;
    auto rx = [](float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); };
    auto ry = [](float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); };
    auto rz = [](float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); };
    const float tread = 1.0f - pace;
    // Treading: arms sculling out to the sides, legs in a slow eggbeater.
    const float scull = std::sin(time * 3.2f);
    HumanoidPose t;
    t.local[UpperArmL] = rz(0.95f) * rx(-0.35f) * ry(0.5f * scull);
    t.local[UpperArmR] = rz(-0.95f) * rx(-0.35f) * ry(-0.5f * scull);
    t.local[ForeArmL] = rx(-0.5f) * rz(0.25f * scull);
    t.local[ForeArmR] = rx(-0.5f) * rz(-0.25f * scull);
    t.local[ThighL] = rx(-0.55f + 0.3f * std::sin(time * 2.6f)) * rz(0.2f);
    t.local[ThighR] = rx(-0.55f + 0.3f * std::sin(time * 2.6f + 3.1f)) * rz(-0.2f);
    t.local[ShinL] = rx(1.0f + 0.25f * std::sin(time * 2.6f + 1.2f));
    t.local[ShinR] = rx(1.0f + 0.25f * std::sin(time * 2.6f + 4.3f));
    t.local[Head] = rx(-0.1f);
    // The crawl: each arm swings all the way round (rotX(-a): forward and up over the head, then
    // pulled back down under the body), the other half a turn behind; the body rolls toward the
    // arm that's pulling; the head turns to breathe every other stroke; the legs flutter.
    HumanoidPose c;
    const float a = std::fmod(stroke, 6.2831853f);
    c.local[UpperArmL] = rx(-a) * rz(0.15f);
    c.local[UpperArmR] = rx(-std::fmod(stroke + 3.1415927f, 6.2831853f)) * rz(-0.15f);
    // Elbows bend on the recovery (arm out of the water, coming forward), straight on the pull.
    c.local[ForeArmL] = rx(-0.9f * std::max(std::sin(a), 0.0f));
    c.local[ForeArmR] = rx(-0.9f * std::max(std::sin(a + 3.1415927f), 0.0f));
    const float roll = 0.45f * std::sin(a);
    c.local[Spine] = ry(roll * 0.5f);
    c.local[Chest] = ry(roll * 0.5f);
    c.local[Head] = rx(-0.55f) * ry(-roll * 0.6f + 0.6f * std::max(std::sin(stroke * 0.5f), 0.0f) * std::sin(a));
    const float kick = std::sin(stroke * 3.0f);
    c.local[ThighL] = rx(0.22f * kick);
    c.local[ThighR] = rx(-0.22f * kick);
    c.local[ShinL] = rx(0.25f + 0.2f * std::max(-kick, 0.0f));
    c.local[ShinR] = rx(0.25f + 0.2f * std::max(kick, 0.0f));
    c.local[FootL] = rx(0.9f);
    c.local[FootR] = rx(0.9f);
    for (int b = 0; b < BoneCount; ++b)
        p.local[size_t(b)] = glm::slerp(c.local[size_t(b)], t.local[size_t(b)], tread);
    return p;
}

} // namespace

void Player::startSwimming()
{
    glm::vec3 chest = m_controller.position() + glm::vec3(0.0f, kChestAboveFeet, 0.0f);
    glm::vec3 vel = velocity();
    if (m_state == State::Ragdoll) {
        chest = m_bones[Chest].position;
        vel = m_ragdoll.velocity(Pelvis);
        m_ragdoll.deactivate();
    } else if (m_state == State::InCar) {
        chest = m_bones[Chest].position;
        vel = glm::vec3(0.0f);
    }
    m_state = State::Swimming;
    m_stateTime = 0.0f;
    m_crouched = false;
    m_diving = false;
    m_swim.chest = chest;
    m_swim.velocity = vel;
    m_swim.yaw = m_yaw;
    m_swim.pace = 0.0f;
    m_controller.teleport(chest - glm::vec3(0.0f, kChestAboveFeet, 0.0f));
    redline::log::info("Into the water");
}

void Player::stopSwimming(const glm::vec3& feet)
{
    teleport(feet, m_swim.yaw);
}

void Player::climbAboard(const water::BoatGrip& grip, const glm::mat4& deckToWorld)
{
    m_climbGrip = grip;
    climbFrame = deckToWorld;
    m_climbTime = 0.0f;
    m_state = State::Climbing;
    m_stateTime = 0.0f;
    m_diving = false;
    m_controller.park(m_controller.position()); // the capsule waits until he's on deck
    redline::log::info("Climbing aboard");
}

void Player::stepClimbing(float dt)
{
    m_climbTime += dt;
    redline::physics::HumanoidPose pose;
    glm::vec3 feet;
    glm::quat facing;
    motion::climbAboardPose(std::min(m_climbTime, motion::kClimbAboardTime), m_climbGrip, climbFrame, m_rig, pose, feet, facing);
    const glm::vec3 f = facing * glm::vec3(0, 0, 1);
    m_yaw = std::atan2(f.x, f.z);
    m_rig.poseToWorld(pose, feet, facing, m_bones);
    if (m_climbTime >= motion::kClimbAboardTime) {
        // On his feet on the sole: walking again, riding the deck.
        teleportMoving(feet + glm::vec3(0.0f, 0.03f, 0.0f), m_yaw, climbFrameVelocity);
        redline::log::info("Aboard");
    }
}

void Player::stepSwimming(const PlayerInput& input, float dt)
{
    const glm::vec3 camForward(std::sin(input.cameraYaw), 0.0f, -std::cos(input.cameraYaw));
    const glm::vec3 camRight(std::cos(input.cameraYaw), 0.0f, std::sin(input.cameraYaw));
    water::SwimInput in;
    in.wish = camForward * input.move.y + camRight * input.move.x;
    in.sprint = input.sprint && body.canSprint;
    if (input.crouch)
        m_diving = !m_diving; // crouch dives; again to come up
    if (m_diving && m_swim.breath < water::Swimmer::kBreath * 0.15f)
        m_diving = false;     // lungs bursting: up you go
    in.dive = m_diving;
    if (water)
        m_swim.step(*water, in, swimBottom, dt);
    // The capsule follows (walls, pier legs and hulls stop it), the swimmer keeps its own height.
    const glm::vec3 want = m_swim.chest - glm::vec3(0.0f, kChestAboveFeet, 0.0f);
    m_controller.update(dt, (want - m_controller.position()) / std::max(dt, 1e-4f));
    const glm::vec3 got = m_controller.position();
    m_swim.chest.x = got.x;
    m_swim.chest.z = got.z;
    if (glm::length(glm::vec2(got.x - want.x, got.z - want.z)) > 0.02f) {
        // Swam into something: lose the speed going into it.
        m_swim.velocity.x *= 0.5f;
        m_swim.velocity.z *= 0.5f;
    }
    m_yaw = m_swim.yaw;
    // The body: tipped forward as the pace picks up (headfirst down when diving), the chest where the swimmer is.
    const float lie = 1.35f * m_swim.pace + (m_diving && m_swim.depth < 3.0f ? 0.45f : 0.0f);
    const glm::quat rot = yawRotation(m_yaw) * glm::angleAxis(lie, glm::vec3(1, 0, 0));
    const glm::vec3 feet = m_swim.chest - rot * m_rig.restJoint(Chest);
    m_rig.poseToWorld(swimPose(m_swim.stroke, m_swim.pace, m_time), feet, rot, m_bones);
}

void Player::stepOnFoot(const PlayerInput& input, float dt)
{
    // Where the player wants to go, relative to the camera.
    const glm::vec3 camForward(std::sin(input.cameraYaw), 0.0f, -std::cos(input.cameraYaw));
    const glm::vec3 camRight(std::cos(input.cameraYaw), 0.0f, std::sin(input.cameraYaw));
    glm::vec3 wish = camForward * input.move.y + camRight * input.move.x;
    if (body.frozen)
        wish = glm::vec3(0.0f);
    float amount = std::min(glm::length(wish), 1.0f);
    if (amount > 1e-3f) {
        wish = glm::normalize(wish) * amount;
        if (body.stagger > 0.0f) {
            // Drunk: the way you walk wanders off to the side and back.
            const glm::vec3 side(wish.z, 0.0f, -wish.x);
            const float drift = std::sin(m_time * 1.3f) * 0.6f + std::sin(m_time * 2.9f + 1.7f) * 0.4f;
            wish = glm::normalize(wish + side * drift * body.stagger * 0.9f) * amount;
        }
    }
    if (input.crouch)
        m_crouched = !m_crouched;
    if (input.sprint && amount > 0.05f && m_crouched && body.canSprint)
        m_crouched = false; // breaking into a run stands you up
    m_crouchBlend += ((m_crouched ? 1.0f : 0.0f) - m_crouchBlend) * std::min(1.0f, dt * 8.0f);
    if (m_takedown > 0.0f) {
        m_takedown = std::max(0.0f, m_takedown - dt);
        wish = glm::vec3(0.0f);
        amount = 0.0f;
    }
    // The phone's camera turns him like aiming does: toward what he shoots (or away from the lens).
    const bool aiming = weaponHold.aiming || phoneCamera != 0 || gearAim;
    const float faceYaw = weaponHold.aiming || gearAim ? aimYaw : phoneCameraYaw;
    float maxSpeed = input.walk ? kWalkSpeed : (input.sprint && body.canSprint) ? kSprintSpeed : kJogSpeed;
    if (m_crouched)
        maxSpeed = input.walk ? kSneakSlow : kSneakSpeed;
    maxSpeed *= body.speed;
    if (m_flinch > 0.0f)
        maxSpeed *= 1.0f - 0.5f * (m_flinch / 0.35f); // jolted by a hit: a half step, then on
    if (aiming)
        maxSpeed = std::min(maxSpeed, kAimMoveSpeed * std::min(body.speed, 1.0f)); // careful steps with a weapon up
    glm::vec3 target = wish * maxSpeed;
    if (fightRooted)
        target = glm::vec3(0.0f);
    if (glm::length(fightDrive) > 0.01f)
        target = fightDrive; // stepping in with a strike, thrown about in a clinch

    const bool grounded = m_controller.onGround();
    float accel = !grounded ? kAirControl : glm::length(fightDrive) > 0.01f ? 40.0f : amount > 0.05f ? kGroundAccel : kGroundBrake;
    if (grounded && footGrip < 1.0f)
        accel = std::min(accel, std::max(footGrip, 0.05f) * 9.81f * 1.1f); // on ice: you shuffle off, and slide to a stop
    m_horizontalVelocity = moveToward(m_horizontalVelocity, target, accel * dt);

    // Turn the body to face the way it's going.
    float turn = 0.0f;
    bool turning = false;
    if (aiming) {
        // Face the aim and strafe.
        const float diff = wrapAngle(faceYaw - m_yaw);
        turn = diff * std::min(1.0f, kAimTurnRate * dt);
        m_yaw = wrapAngle(m_yaw + turn);
        turn *= 0.2f; // no leaning into a strafe
    } else if (amount > 0.05f && grounded) {
        const float desired = std::atan2(wish.x, wish.z);
        const float diff = wrapAngle(desired - m_yaw);
        // He goes where he's sent at once; his body comes round after it like a spring, quicker the faster he moves.
        const float w = 9.0f + 1.6f * std::min(glm::length(m_horizontalVelocity), 6.0f);
        m_turnSpeed = (m_turnSpeed + w * w * diff * dt) / ((1.0f + w * dt) * (1.0f + w * dt));
        turn = m_turnSpeed * dt;
        m_yaw = wrapAngle(m_yaw + turn);
        turning = true;
        m_turnLeft += (wrapAngle(desired - m_yaw) - m_turnLeft) * std::min(1.0f, 14.0f * dt);
    }
    if (!turning) {
        m_turnSpeed = 0.0f;
        m_turnLeft -= m_turnLeft * std::min(1.0f, 8.0f * dt);
    }

    // Up and down: stand on the ground, jump, fall.
    const glm::vec3 current = m_controller.velocity();
    const glm::vec3 ground = m_controller.groundVelocity();
    glm::vec3 v(0.0f);
    if (grounded && current.y - ground.y < 0.1f) {
        v.y = ground.y;
        if (input.jump && body.canJump && !body.frozen && m_takedown <= 0.0f)
            v.y += kJumpSpeed;
    } else {
        v.y = current.y;
    }
    v.y += m_world.gravity().y * dt;
    // Off the ground he keeps the speed of what he last stood on (jumping off a moving deck).
    if (grounded)
        m_carried = {ground.x, 0.0f, ground.z};
    v.x = m_horizontalVelocity.x + m_carried.x;
    v.z = m_horizontalVelocity.z + m_carried.z;
    if (!grounded)
        m_fallSpeed = std::max(m_fallSpeed, -current.y);

    const float heightBefore = m_controller.position().y;
    m_controller.update(dt, v);
    // Held up without standing on anything (on the edge of a floor seam in a cabin, his toes on a lip): he doesn't
    // fall, so his speed doesn't build up as if he did. Left to build, it reached 9 m/s while he stood still in the
    // Brambling and knocked him down when the floor took him again.
    if (!m_controller.onGround()) {
        const float sank = (m_controller.position().y - heightBefore) / dt;
        glm::vec3 vel = m_controller.velocity();
        if (vel.y < sank - 0.5f) {
            vel.y = sank;
            m_controller.setVelocity(vel);
        }
    }

    // What actually happened (walls stop you; don't keep pushing into them).
    const glm::vec3 actual = m_controller.velocity();
    const bool nowGrounded = m_controller.onGround();
    if (nowGrounded) {
        glm::vec3 h(actual.x - ground.x, 0.0f, actual.z - ground.z);
        if (glm::length(h) < glm::length(m_horizontalVelocity))
            m_horizontalVelocity = h;
    }

    // --- Knocked down? ---
    if (!grounded && nowGrounded) {
        if (m_fallSpeed > 6.0f)
            m_landing = std::max(m_landing, m_fallSpeed);
        if (m_fallSpeed > kHardLanding) {
            redline::log::info("Hard landing: knocked down");
            startRagdoll(m_horizontalVelocity + glm::vec3(0.0f, -m_fallSpeed * 0.5f, 0.0f));
            return;
        }
        m_fallSpeed = 0.0f;
    }
    if (nowGrounded)
        m_fallSpeed = 0.0f;
    if (!nowGrounded && actual.y < -kFreeFall) {
        startRagdoll(actual);
        return;
    }
    if (m_controller.lastHitMomentum() > kHeavyHit) {
        redline::log::info("Hit by something heavy: knocked down");
        startRagdoll(actual + m_controller.lastHitDirection() * (m_controller.lastHitMomentum() / m_rig.mass()));
        return;
    }
    if (m_controller.lastHitMomentum() > kHeavyHit * 0.35f) {
        // Bumped hard (a crate, a car nudging past): stagger and try to stay up.
        motion::Hit h;
        h.kind = motion::Hit::Kind::Push;
        h.bone = Pelvis;
        h.impulse = m_controller.lastHitDirection() * m_controller.lastHitMomentum() * 0.6f;
        stagger(h);
        return;
    }
    if (input.toggleRagdoll) {
        // Stumble forward and go down.
        const glm::vec3 facing(std::sin(m_yaw), 0.0f, std::cos(m_yaw));
        startRagdoll(actual + facing * 1.2f);
        return;
    }

    // --- Animate ---
    const float speed = glm::length(glm::vec3(actual.x - ground.x, 0.0f, actual.z - ground.z));
    m_loco.speed = nowGrounded ? speed : m_loco.speed;
    // Letting go: from a walking pace down he is already standing as far as the capture goes, and what is left of the
    // stride fades out of that stand (braking would otherwise clap his legs together within three frames).
    const bool settle = nowGrounded && amount <= 0.05f && glm::length(fightDrive) < 0.01f && !m_crouched && speed < 2.2f;
    if (settle != m_settling) // and setting off again, the stand fades out of the stride
        m_settle.transition();
    m_settling = settle;
    if (m_settling)
        m_loco.speed = 0.0f;
    // How the walk looks: a limp, drunk weaving, or the everyday walk.
    // Crouched (stealth): the motion-captured crouch walk.
    const motion::Gait upright = body.limp > 0.35f ? (body.limpLeft ? motion::Gait::HurtLegLeft : motion::Gait::HurtLeg)
                               : body.stagger > 0.4f ? motion::Gait::Drunk : stroll;
    m_loco.gait = m_crouched ? motion::Gait::Crouch : upright;
    float advance = strideAdvance(speed * dt, speed, m_loco);
    constexpr float kLadySteady = 0.65f; // how much of her legs is the everyday walk's (below), whose stride they then keep
    if (m_loco.gait == motion::Gait::Lady && motion::available()) {
        LocomotionState plain = m_loco;
        plain.gait = motion::Gait::Normal;
        const float everyday = strideAdvance(speed * dt, speed, plain);
        if (advance > 0.0f && everyday > 0.0f)
            advance = 1.0f / glm::mix(1.0f / advance, 1.0f / everyday, kLadySteady);
    }
    // Shorter legs sweep less ground at a run than the capture's: quicker steps, or her feet slip forward under her. (The walk is already in step.)
    if (const float legs = m_rig.height() / kStrideHeight; legs < 0.99f && !m_crouched)
        advance *= glm::mix(1.0f, 1.0f / legs, std::clamp((speed - 2.0f) / 1.0f, 0.0f, 1.0f));
    m_loco.phase = std::fmod(m_loco.phase + advance, 2.0f * kPi);
    m_loco.grounded = nowGrounded;
    m_loco.verticalSpeed = actual.y;
    m_loco.time = m_time;
    const float leanTarget = dt > 0.0f ? std::clamp(turn / dt * 0.15f * std::min(speed / 4.0f, 1.0f), -1.0f, 1.0f) : 0.0f;
    m_loco.lean += (leanTarget - m_loco.lean) * std::min(1.0f, 8.0f * dt);
    redline::physics::HumanoidPose pose;
    {
        // Ease between the upright and the crouched walk (same phase, so the feet agree).
        LocomotionState up = m_loco, low = m_loco;
        up.gait = upright;
        low.gait = motion::Gait::Crouch;
        if (!motion::available() || m_crouchBlend <= 0.01f)
            pose = locomotionPose(up);
        else if (m_crouchBlend >= 0.99f)
            pose = locomotionPose(low);
        else
            pose = blendPoses(locomotionPose(up), locomotionPose(low), m_crouchBlend);
        if (stroll == motion::Gait::Lady && up.gait == stroll && m_crouchBlend < 0.99f && motion::available()) {
            // The "graceful lady" capture struts, one arm flung wide: legs, hips and back come from it, the arms mostly the everyday walk's (same phase).
            LocomotionState plain = up;
            plain.gait = motion::Gait::Normal;
            const redline::physics::HumanoidPose calm = locomotionPose(plain);
            for (const int b : {redline::physics::UpperArmL, redline::physics::ForeArmL, redline::physics::UpperArmR, redline::physics::ForeArmR})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], calm.local[size_t(b)], 0.85f * (1.0f - m_crouchBlend));
            // Its feet are also dragged some 15 cm sideways while they carry her; the everyday walk's stay put. Mostly that one's legs, the strut left in the hips.
            const float steady = kLadySteady * (1.0f - m_crouchBlend);
            for (const int b : {redline::physics::Pelvis, redline::physics::ThighL, redline::physics::ShinL, redline::physics::FootL, redline::physics::ThighR, redline::physics::ShinR, redline::physics::FootR})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], calm.local[size_t(b)], steady);
            pose.pelvisOffset = glm::mix(pose.pelvisOffset, calm.pelvisOffset, steady);
        }
        m_settle.halflife = 0.13f;
        m_settle.update(pose, dt);
        // Coming round, he looks where he's going first, and his shoulders follow his head.
        const float look = std::clamp(m_turnLeft, -1.2f, 1.2f) * (1.0f - m_crouchBlend);
        const auto twist = [&](int b, float a) { pose.local[size_t(b)] = glm::normalize(glm::angleAxis(a, glm::vec3(0.0f, 1.0f, 0.0f)) * pose.local[size_t(b)]); };
        twist(redline::physics::Chest, 0.20f * look);
        twist(redline::physics::Head, 0.35f * look);
    }
    if (body.limp > 0.01f && speed > 0.2f && !motion::available()) {
        // A limp: the bad leg stays stiff, and the hips drop each time it takes the weight.
        using namespace redline::physics;
        const int shin = body.limpLeft ? ShinL : ShinR;
        pose.local[size_t(shin)] = glm::slerp(pose.local[size_t(shin)], glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.6f * body.limp);
        const float onBadLeg = std::max(0.0f, std::sin(m_loco.phase + (body.limpLeft ? kPi : 0.0f)));
        pose.pelvisOffset.y -= 0.06f * body.limp * onBadLeg;
        pose.local[Spine] = pose.local[Spine] *
            glm::angleAxis((body.limpLeft ? 1.0f : -1.0f) * 0.12f * body.limp * onBadLeg, glm::vec3(0.0f, 0.0f, 1.0f));
    }
    if (body.frozen) // doubled over
        pose.local[redline::physics::Spine] = pose.local[redline::physics::Spine] * glm::angleAxis(0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
    if (m_crouchBlend > 0.01f && nowGrounded && !motion::available())
        pose = blendPoses(pose, stealth::sneakPose(m_loco), m_crouchBlend); // (no mocap: the hand-made crouch)
    combat::applyWeaponHold(pose, weaponHold, m_rig);
    if (m_takedown > 0.0f)
        stealth::takedownArms(pose, 1.0f - m_takedown / m_takedownLength, weaponHold.posed);
    if (fightStance.mode != fight::Stance::Mode::Off && m_takedown <= 0.0f) {
        fight::Stance st = fightStance;
        st.moving = speed > 0.5f && nowGrounded;
        fight::applyStance(pose, st, m_rig);
    }
    if (diceStance.mode != dice::DiceStance::Mode::Off) {
        dice::applyDiceStance(pose, diceStance, m_rig);
        if (speed < 0.3f)
            m_yaw = wrapAngle(m_yaw + wrapAngle(diceYaw - m_yaw) * std::min(1.0f, 7.0f * dt * diceStance.blend));
    }
    // Saying something to somebody: the captured talkers' back and arms (if his hands are empty), over his own legs.
    {
        using namespace redline::physics;
        const bool free = !weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && phoneCamera == 0 && m_takedown <= 0.0f &&
                          fightStance.mode == fight::Stance::Mode::Off && diceStance.mode == dice::DiceStance::Mode::Off;
        m_say += ((saying && free ? 1.0f : 0.0f) - m_say) * std::min(1.0f, dt * 4.0f);
        redline::physics::HumanoidPose talk;
        if (m_say > 0.01f && motion::available() && motion::talking(m_time, 0u, talk)) {
            const float arms = m_say * (1.0f - std::clamp(speed / 1.2f, 0.0f, 1.0f));
            for (const int b : {UpperArmL, ForeArmL, UpperArmR, ForeArmR})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], talk.local[size_t(b)], arms * (b == UpperArmL || b == UpperArmR ? 0.24f : 0.50f)); // the capture throws its arms wide: a street conversation doesn't
            // Elbows stay near his ribs, however wide the capture's went.
            for (const int b : {UpperArmL, UpperArmR}) {
                const float out = b == UpperArmL ? 1.0f : -1.0f;
                const glm::vec3 along = pose.local[size_t(b)] * glm::vec3(0.0f, -1.0f, 0.0f);
                const float wide = along.x * out, most = 0.17f; // ten degrees
                if (wide > most && along.y < 0.0f) {
                    const float kept = most + 0.25f * (wide - most);
                    const glm::vec3 in = glm::normalize(glm::vec3(kept * out, along.y, along.z));
                    pose.local[size_t(b)] = glm::normalize(glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::quat(along, in), arms) * pose.local[size_t(b)]);
                }
            }
            for (const int b : {Spine, Chest, Head})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], talk.local[size_t(b)], 0.6f * arms);
        }
    }
    if (phoneRaise > 0.001f) {
        // The phone: the mocap clip's arms and head over whatever the legs are doing
        // (the hand-made pose if the clips aren't there).
        const float w = phoneRaise * phoneRaise * (3.0f - 2.0f * phoneRaise);
        const motion::Activity act = phoneAtEar ? motion::Activity::PhoneCall : motion::Activity::PhoneText;
        if (!motion::layerActivity(act, m_time, 0x7e0u, pose, w)) {
            redline::physics::HumanoidPose held = pose;
            if (phoneAtEar)
                phoneToEar(held);
            else
                phoneInHands(held);
            pose = blendPoses(pose, held, w);
        }
    }
    // Equipment in his hands: arm IK over whatever the legs are doing.
    gearHold.posed = false;
    if (gearHold.pose != gear::HoldPose::None && m_takedown <= 0.0f)
        gear::applyGearHold(pose, gearHold, m_rig, m_controller.position(), yawRotation(m_yaw));
    // The camera app: the hold eases in over a quarter second and out again.
    if (phoneCamera != 0)
        m_cameraMode = phoneCamera;
    m_cameraBlend = std::clamp(m_cameraBlend + (phoneCamera != 0 ? dt : -dt) / 0.25f, 0.0f, 1.0f);
    if (m_cameraBlend <= 0.0f)
        m_cameraMode = 0;
    // At ease: the captured idles were people of other proportions, and on him their knees and elbows stay bent.
    // Legs (and empty arms) hang straighter, then the hips move so the feet stay where they were, flat on the ground.
    {
        using namespace redline::physics;
        const float still = 1.0f - std::clamp(speed / 0.6f, 0.0f, 1.0f);
        const bool busy = fightStance.mode != fight::Stance::Mode::Off || diceStance.mode != dice::DiceStance::Mode::Off || m_takedown > 0.0f;
        const float goal = nowGrounded && !busy && !body.frozen && motion::available() ? still * (1.0f - m_crouchBlend) : 0.0f;
        m_atEase += (goal - m_atEase) * std::min(1.0f, dt * 6.0f);
        if (m_atEase > 0.01f) {
            const glm::quat rest(1.0f, 0.0f, 0.0f, 0.0f), level(1.0f, 0.0f, 0.0f, 0.0f);
            std::array<BoneTransform, BoneCount> was, now;
            m_rig.poseToWorld(pose, glm::vec3(0.0f), level, was);
            // Hips level (they keep their heading, and the spine keeps its own line), so the legs come down under him.
            const glm::quat hips = pose.local[Pelvis];
            const glm::vec3 ahead = hips * glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::quat heading = glm::angleAxis(std::atan2(ahead.x, ahead.z), glm::vec3(0.0f, 1.0f, 0.0f));
            pose.local[Pelvis] = glm::slerp(hips, heading, 0.75f * m_atEase);
            pose.local[Spine] = glm::normalize(glm::inverse(pose.local[Pelvis]) * hips * pose.local[Spine]);
            for (const int b : {ThighL, ShinL, FootL, ThighR, ShinR, FootR})
                pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], rest, 0.70f * m_atEase);
            if (!weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0)
                for (const int b : {ForeArmL, ForeArmR})
                    pose.local[size_t(b)] = glm::slerp(pose.local[size_t(b)], rest, 0.45f * m_atEase * (1.0f - m_say));
            // Nobody stands on both legs alike: the weight rests on one, that hip rides up, the other knee gives,
            // the spine leans back over it, and every ten seconds or so they change over. (+ = on the left leg)
            {
                const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
                const float side = std::tanh(4.0f * std::sin(m_time * 0.28f + 0.4f)) * m_atEase;
                const float slight = std::clamp((1.0f - m_rig.shoulders()) / 0.08f, 0.0f, 1.0f); // wider hips under narrower shoulders: more of it shows
                const float roll = (0.070f + 0.026f * slight) * side, lean = 0.032f * side;
                const auto before = [&](int b, float a, const glm::vec3& axis) { pose.local[size_t(b)] = glm::normalize(glm::angleAxis(a, axis) * pose.local[size_t(b)]); };
                pose.local[Pelvis] = glm::normalize(pose.local[Pelvis] * glm::angleAxis(roll, Z));
                before(Spine, -1.45f * roll, Z);
                before(Head, 0.55f * roll, Z);
                const float drop = std::abs(m_rig.restJoint(ThighL).x - m_rig.restJoint(ThighR).x) * std::abs(std::sin(roll));
                const float leg = std::max(0.3f, m_rig.restJoint(ThighL).y - m_rig.restJoint(FootL).y);
                const float bend = std::acos(std::clamp(1.0f - (drop + 0.004f * std::abs(side)) / leg, 0.9f, 1.0f)); // the knee that takes up the lower hip
                for (const bool left : {true, false}) {
                    const float loose = left ? std::max(0.0f, -side) : std::max(0.0f, side), k = std::abs(side) > 1e-3f ? bend * loose / std::abs(side) : 0.0f;
                    before(left ? ThighL : ThighR, -k, X);
                    before(left ? ThighL : ThighR, (left ? 0.10f : -0.10f) * m_atEase, Y);
                    before(left ? ThighL : ThighR, -roll - lean, Z);
                    before(left ? ShinL : ShinR, 2.0f * k, X);
                    before(left ? FootL : FootR, -k, X);
                    before(left ? FootL : FootR, lean, Z);
                    if (!weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0) {
                        before(left ? UpperArmL : UpperArmR, 0.09f * loose - 0.03f * m_atEase, X); // the arm on the loose side hangs further back, its elbow softer
                        before(left ? ForeArmL : ForeArmR, -(0.20f + 0.05f * slight) * loose, X);
                        before(left ? UpperArmL : UpperArmR, (left ? 0.075f : -0.075f) * m_atEase, Z); // far enough out that the curled fingers rest on the thigh, not in it
                    }
                }
            }
            m_rig.poseToWorld(pose, glm::vec3(0.0f), level, now);
            // Loose hands turn their palms to the thighs, thumbs forward and a little in: the captured idles leave the backs of the hands ahead.
            if (!weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0)
                for (const int b : {ForeArmL, ForeArmR}) {
                    const glm::vec3 in(b == ForeArmL ? -0.35f : 0.35f, 0.0f, 1.0f);
                    const glm::vec3 want = glm::inverse(now[size_t(b)].rotation) * (heading * glm::normalize(in)); // where forward is, seen from the forearm (it runs down its own -Y, thumb to +Z)
                    if (want.x * want.x + want.z * want.z > 0.09f) {
                        const float twist = std::clamp(std::atan2(want.x, want.z), -1.9f, 1.9f);
                        pose.local[size_t(b)] = glm::normalize(pose.local[size_t(b)] * glm::angleAxis(0.85f * m_atEase * (1.0f - m_say) * twist, glm::vec3(0.0f, 1.0f, 0.0f)));
                    }
                }
            glm::vec3 shift = 0.5f * (was[FootL].position + was[FootR].position - now[FootL].position - now[FootR].position);
            shift.y = m_rig.restJoint(FootL).y - std::min(now[FootL].position.y, now[FootR].position.y);
            pose.pelvisOffset += glm::vec3(shift.x, shift.y, shift.z) * m_atEase;
        }
        // Walking (motion::locomotion keeps the feet on the ground), arms hang nearer his sides than the capture's, whose shoulders were broader than his.
        const auto ramp = [](float x, float a, float b) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        const float pace = ramp(speed, 0.2f, 0.9f) * (1.0f - ramp(speed, 2.2f, 3.2f));
        const float tall = nowGrounded && !busy && !body.frozen && motion::available() ? pace * (1.0f - m_crouchBlend) * (1.0f - std::clamp(body.limp, 0.0f, 1.0f)) : 0.0f;
        m_walkTall += (tall - m_walkTall) * std::min(1.0f, dt * 6.0f);
        if (m_walkTall > 0.01f && !weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0) {
            const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
            // The captured strolls carry the forearms ahead of the body all the way round, elbows bent. Loose arms swing from
            // the shoulder: a little ahead, well behind, each with the other side's leg, and the elbow only softly bent.
            const auto ahead = [&](int thigh) { const glm::vec3 d = pose.local[size_t(thigh)] * glm::vec3(0.0f, -1.0f, 0.0f); return std::atan2(d.z, -d.y); };
            const float legs = std::clamp(ahead(ThighR) - ahead(ThighL), -1.2f, 1.2f), loose = m_walkTall * (1.0f - m_say); // + = the right leg is ahead
            for (const bool left : {true, false}) {
                glm::quat& upper = pose.local[left ? UpperArmL : UpperArmR];
                glm::quat& fore = pose.local[left ? ForeArmL : ForeArmR];
                const float back = 0.07f - 0.05f * (left ? legs : -legs);
                upper = glm::normalize(glm::angleAxis((left ? -0.12f : 0.12f) * m_walkTall, Z) * glm::angleAxis(back * loose, X) * upper);
                fore = glm::normalize(glm::slerp(fore, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.35f * loose));
                if (stroll == motion::Gait::Lady) { // the everyday walk's arms are uneven, one flung ahead and one dead still: hers swing alike, each with the other side's leg
                    const float fwd = 0.42f * (left ? legs : -legs) - 0.04f;
                    upper = glm::normalize(glm::slerp(upper, glm::angleAxis(left ? 0.05f : -0.05f, Z) * glm::angleAxis(-fwd, X), 0.65f * loose));
                    fore = glm::normalize(glm::slerp(fore, glm::angleAxis(-0.20f - 0.45f * std::max(fwd, 0.0f), X), 0.55f * loose));
                }
            }
            // On a slighter build the walk shows in the hips: the one over the standing leg rides up, and the spine evens it out.
            if (const float slight = std::clamp((1.0f - m_rig.shoulders()) / 0.08f, 0.0f, 1.0f); slight > 0.0f) {
                const float rate = dt > 0.0f ? std::clamp((legs - m_legsWere) / dt / 3.0f, -1.0f, 1.0f) : 0.0f; // + = the left leg carries
                m_legsWere = legs;
                m_hipSway += (rate - m_hipSway) * std::min(1.0f, dt * 12.0f);
                const float roll = (stroll == motion::Gait::Lady ? 0.025f : 0.060f) * m_hipSway * slight * m_walkTall; // (that capture's hips move by themselves)
                const auto before = [&](int b, float a) { pose.local[size_t(b)] = glm::normalize(glm::angleAxis(a, Z) * pose.local[size_t(b)]); };
                pose.local[Pelvis] = glm::normalize(pose.local[Pelvis] * glm::angleAxis(roll, Z));
                before(ThighL, -roll);
                before(ThighR, -roll);
                before(Spine, -1.25f * roll);
                before(Head, 0.25f * roll);
            }
            // A hand never passes through his hip: where it would swing in too close, the whole arm hangs that much wider.
            std::array<BoneTransform, BoneCount> now;
            m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), now);
            const glm::quat hips = now[Pelvis].rotation;
            for (const bool left : {true, false}) {
                const BoneTransform& f = now[left ? ForeArmL : ForeArmR];
                const glm::vec3 hand = glm::inverse(hips) * (f.position + f.rotation * glm::vec3(0.0f, -0.34f, 0.0f) - now[Pelvis].position);
                const float close = 0.262f - (left ? hand.x : -hand.x), wider = 0.5f * (close + std::sqrt(close * close + 0.0009f)); // (eased, so it never snaps)
                glm::quat& upper = pose.local[left ? UpperArmL : UpperArmR];
                upper = glm::normalize(glm::angleAxis((left ? 1.0f : -1.0f) * loose * std::min(wider / 0.6f, 0.35f), Z) * upper);
            }
            m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), now);
            // Thumbs forward and a little in, as when he stands; half of the capture's own turn stays.
            for (const int b : {ForeArmL, ForeArmR}) {
                const glm::vec3 want = glm::inverse(now[size_t(b)].rotation) * glm::normalize(glm::vec3(b == ForeArmL ? -0.35f : 0.35f, 0.0f, 1.0f));
                if (want.x * want.x + want.z * want.z > 0.09f)
                    pose.local[size_t(b)] = glm::normalize(pose.local[size_t(b)] * glm::angleAxis(0.5f * loose * std::clamp(std::atan2(want.x, want.z), -1.9f, 1.9f), Y));
            }
        }
        // Narrower shoulders over wider hips: the elbows rest in at the waist and the forearms angle out past the hips.
        if (const float slight = std::clamp((1.0f - m_rig.shoulders()) / 0.08f, 0.0f, 1.0f) * std::max(m_atEase, m_walkTall) * (1.0f - m_say);
            slight > 0.01f && !weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0)
            for (const bool left : {true, false}) {
                const glm::vec3 Z(0.0f, 0.0f, left ? 1.0f : -1.0f);
                glm::quat& upper = pose.local[left ? UpperArmL : UpperArmR];
                glm::quat& fore = pose.local[left ? ForeArmL : ForeArmR];
                upper = glm::normalize(glm::angleAxis(-0.105f * slight, Z) * upper);
                fore = glm::normalize(glm::angleAxis(0.150f * slight, glm::inverse(upper) * Z) * fore);
            }
        // Hands at his sides: off the thighs, not into them (the 12-29 playtest: standing, his fingers sank into his
        // jeans). The fingertips stay off the thigh (its half-width there with the hip, 16.5 cm at the top to 7.5 at the knee, and 6 cm for the relaxed fingers curling in),
        // the arm swung out from the shoulder only as far as that takes.
        static const bool oldIdleHands = std::getenv("REDLINE_OLD_IDLE_HANDS") != nullptr;
        if (!oldIdleHands && nowGrounded && !weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f &&
            m_cameraMode == 0 && !body.frozen)
            for (int pass = 0; pass < 2; ++pass) {
                std::array<BoneTransform, BoneCount> now;
                m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), now);
                const glm::quat toHips = glm::inverse(now[Pelvis].rotation);
                for (const bool left : {true, false}) {
                    const float s = left ? 1.0f : -1.0f;
                    const BoneTransform& f = now[left ? ForeArmL : ForeArmR];
                    const glm::vec3 hand = toHips * (f.position + f.rotation * glm::vec3(0.0f, -0.45f * m_rig.height() / 1.78f, 0.0f) - now[Pelvis].position); // (the fingertips)
                    const glm::vec3 hip = toHips * (now[left ? ThighL : ThighR].position - now[Pelvis].position);
                    const glm::vec3 knee = toHips * (now[left ? ShinL : ShinR].position - now[Pelvis].position);
                    const float t = std::clamp((hand.y - hip.y) / std::min(knee.y - hip.y, -0.05f), 0.0f, 1.0f);
                    const glm::vec3 thigh = hip + (knee - hip) * t;
                    if (std::abs(hand.z - thigh.z) > 0.14f || hand.y > hip.y + 0.05f)
                        continue; // (the hand in front of him or behind, or up at the hip: clear of the thigh)
                    const float gap = s * (hand.x - thigh.x), want = (0.06f + 0.165f - 0.09f * t) * m_rig.height() / 1.78f; // (the thigh's half-width there, hip to knee, and a finger's)
                    if (gap >= want)
                        continue;
                    const glm::vec3 shoulder = toHips * (now[left ? UpperArmL : UpperArmR].position - now[Pelvis].position);
                    const float reach = std::max(glm::length(glm::vec2(hand.x - shoulder.x, hand.y - shoulder.y)), 0.3f);
                    glm::quat& upper = pose.local[left ? UpperArmL : UpperArmR];
                    upper = glm::normalize(glm::angleAxis(std::min((want - gap) / reach, 0.25f), glm::vec3(0.0f, 0.0f, s)) * upper);
                }
            }
        // Running with empty hands: the captured arms fold their hands together over the belly, palms down. His stay
        // each on its own side, and the thumbs come up.
        const bool empty = !weaponHold.posed && gearHold.pose == gear::HoldPose::None && phoneRaise < 0.01f && m_cameraMode == 0;
        const float run = nowGrounded && empty && !busy && !body.frozen && motion::available() ? ramp(speed, 2.2f, 3.2f) * (1.0f - m_crouchBlend) * (1.0f - std::clamp(body.limp, 0.0f, 1.0f)) : 0.0f;
        m_jogging += (run - m_jogging) * std::min(1.0f, dt * 6.0f);
        if (m_jogging > 0.01f && empty) {
            const float w = m_jogging * (1.0f - m_say);
            const glm::vec3 Y(0.0f, 1.0f, 0.0f);
            std::array<BoneTransform, BoneCount> now;
            m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), now);
            for (const bool left : {true, false}) {
                const float s = left ? 1.0f : -1.0f;
                const BoneTransform& f = now[left ? ForeArmL : ForeArmR];
                const glm::vec3 hand = glm::inverse(now[Chest].rotation) * (f.position + f.rotation * glm::vec3(0.0f, -0.34f, 0.0f) - now[Chest].position);
                const float close = 0.165f - s * hand.x, out = 0.5f * (close + std::sqrt(close * close + 0.0016f));
                glm::quat& upper = pose.local[left ? UpperArmL : UpperArmR];
                upper = glm::normalize(glm::angleAxis(s * w * std::min(out / 0.36f, 0.7f), Y) * upper);
            }
            m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), now);
            for (const int b : {ForeArmL, ForeArmR}) {
                const glm::vec3 want = glm::inverse(now[size_t(b)].rotation) * glm::normalize(glm::vec3(b == ForeArmL ? -0.45f : 0.45f, 1.0f, 0.2f));
                if (want.x * want.x + want.z * want.z > 0.09f)
                    pose.local[size_t(b)] = glm::normalize(pose.local[size_t(b)] * glm::angleAxis(0.75f * w * std::clamp(std::atan2(want.x, want.z), -1.9f, 1.9f), Y));
            }
        }
    }
    if (m_say > 0.01f) {
        // He faces who he's talking to: of the capture's turns and nods, a third is left.
        using namespace redline::physics;
        std::array<BoneTransform, BoneCount> at;
        m_rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), at);
        const glm::vec3 ahead(0.0f, 0.0f, 1.0f), now = at[Head].rotation * ahead;
        if (now.z > -0.5f) {
            const glm::vec3 to = glm::normalize(glm::mix(now, ahead, 0.68f * m_say));
            glm::quat turned = glm::normalize(glm::quat(now, to) * at[Head].rotation);
            // Held level too: a head tipped to one side all through a line looks sorry for itself.
            const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), to));
            turned = glm::slerp(turned, glm::normalize(glm::quat_cast(glm::mat3(side, glm::cross(to, side), to))), 0.7f * m_say);
            m_nod += (sayStress - m_nod) * std::min(1.0f, dt * 9.0f);
            turned = turned * glm::angleAxis(0.075f * m_nod * m_say, glm::vec3(1.0f, 0.0f, 0.0f)); // down on the word that matters
            pose.local[Head] = glm::normalize(glm::inverse(at[Chest].rotation) * turned);
        }
    }
    motion::limitNeck(pose); // (emotes are deliberate: they go on after the limit)
    if (m_cameraMode != 0)
        motion::applyPhoneCamera(m_cameraMode, selfiePose, m_time, phoneCameraAt, m_rig, pose, m_controller.position(),
                                 yawRotation(m_yaw), m_cameraBlend);
    motion::applyEmote(emote, m_rig, pose, m_controller.position(), yawRotation(m_yaw));
    m_rig.poseToWorld(pose, m_controller.position(), yawRotation(m_yaw), m_bones);
    lockFeet(dt);
    if (m_recoverBlend < 1.0f) {
        // Just caught their balance: ease out of the ragdoll's pose.
        m_recoverBlend = std::min(1.0f, m_recoverBlend + dt / 0.3f);
        const float w = smooth01(m_recoverBlend);
        for (int b = 0; b < BoneCount; ++b) {
            m_bones[size_t(b)].position = glm::mix(m_blendFrom[size_t(b)].position, m_bones[size_t(b)].position, w);
            m_bones[size_t(b)].rotation = glm::slerp(m_blendFrom[size_t(b)].rotation, m_bones[size_t(b)].rotation, w);
        }
    }
}

void Player::lockFeet(float dt)
{
    using namespace redline::physics;
    static const bool off = std::getenv("REDLINE_NO_FOOT_LOCK") != nullptr; // (as it was: for comparing)
    if (off)
        return;
    const glm::vec3 ground = m_controller.position();
    for (int side = 0; side < 2; ++side) {
        FootLock& lock = m_footLock[size_t(side)];
        const int thigh = side == 0 ? ThighL : ThighR, shin = side == 0 ? ShinL : ShinR, foot = side == 0 ? FootL : FootR;
        const glm::vec3 ankle = m_bones[size_t(foot)].position;
        const float rest = m_rig.restJoint(foot).y; // the ankle's height standing
        const float height = ankle.y - ground.y;
        const glm::vec2 drift(ankle.x - lock.at.x, ankle.z - lock.at.z);
        const bool held = lock.on || lock.weight > 0.0f;
        if (!m_loco.grounded || (held && glm::length(drift) > 1.5f) || std::abs(height - rest) > 0.5f) {
            lock = {}; // (in the air, carried off, a jump: nothing to hold)
            continue;
        }
        const bool down = m_loco.grounded && height < rest + 0.025f;
        // Dragged too far while still on the ground (setting off, turning on the spot: the clip's blend from standing
        // slides the feet), it steps: up and over to where the clip has it in 0.18 s, rather than skating there
        // (setting off into a jog skated 0.94 m/s, turning round 0.48). REDLINE_NO_FOOT_STEP=1: as it was.
        static const bool noStep = std::getenv("REDLINE_NO_FOOT_STEP") != nullptr;
        constexpr float kStepSeconds = 0.18f, kStepHeight = 0.08f;
        if (lock.on && (height > rest + 0.06f || glm::length(drift) > 0.35f)) {
            lock.on = false; // up in the air (or dragged too far): let go
            lock.stepping = !noStep && height <= rest + 0.06f;
        } else if (!lock.on && down && lock.weight < 0.05f) {
            lock.on = true;
            lock.stepping = false;
            lock.at = ankle;
        }
        // In quickly as it lands; out as the stride lifts it (by its height, so it slides back to the stride in the
        // air, not along the ground), or over a short moment once it has let go.
        const float lift = 1.0f - std::clamp((height - (rest + 0.01f)) / 0.05f, 0.0f, 1.0f);
        lock.weight = lock.on ? std::min(std::min(1.0f, lock.weight + dt / 0.04f), std::max(lift, glm::length(drift) > 0.25f ? 0.0f : lift))
                              : lock.stepping ? std::max(0.0f, lock.weight - dt / kStepSeconds)
                                              : std::max(0.0f, std::min(lock.weight, lift) - dt / 0.10f);
        if (lock.weight <= 0.001f)
            continue;
        // Where the ankle goes: held where it landed (at the height the stride has it now, so heel and toe still roll).
        glm::vec3 target = glm::mix(ankle, glm::vec3(lock.at.x, ankle.y, lock.at.z), lock.weight * lock.weight * (3.0f - 2.0f * lock.weight));
        if (!lock.on && lock.stepping)
            target.y += kStepHeight * 4.0f * lock.weight * (1.0f - lock.weight); // up and over, not along the ground
        const glm::vec3 hip = m_bones[size_t(thigh)].position, knee = m_bones[size_t(shin)].position;
        const float a = glm::length(knee - hip), b = glm::length(ankle - knee);
        if (a < 1e-3f || b < 1e-3f)
            continue;
        const glm::vec3 pole = knee - (hip + ankle) * 0.5f; // the knee bends the way the stride bent it
        const glm::vec3 newKnee = twoBone(hip, target, a, b, pole);
        // Turn the thigh and shin onto the new line (keeping their twist); the foot keeps its own angle.
        m_bones[size_t(thigh)].rotation = glm::normalize(glm::quat(glm::normalize(knee - hip), glm::normalize(newKnee - hip)) * m_bones[size_t(thigh)].rotation);
        m_bones[size_t(shin)].rotation = glm::normalize(glm::quat(glm::normalize(ankle - knee), glm::normalize(target - newKnee)) * m_bones[size_t(shin)].rotation);
        m_bones[size_t(shin)].position = newKnee;
        m_bones[size_t(foot)].position = target;
    }
}

void Player::startRagdoll(const glm::vec3& velocity)
{
    char msg[128];
    std::snprintf(msg, sizeof msg, "Ragdoll (moving at %.1f m/s)", double(glm::length(velocity)));
    redline::log::info(msg);
    m_ragdoll.activate(m_bones, velocity);
    m_active.startFalling(m_yaw, 0x5EEDu);
    {
        LocomotionState still = m_loco;
        still.speed = 0.0f;
        still.grounded = true;
        holdWeaponThrough(locomotionPose(still));
    }
    m_active.setStayDown(1.0f);
    m_controller.park(m_controller.position());
    m_state = State::Ragdoll;
    m_stateTime = 0.0f;
    m_stillTime = 0.0f;
    m_wantsUp = false;
    m_fallSpeed = 0.0f;
}

void Player::stepRagdoll(const PlayerInput& input, float dt)
{
    const float speed = m_ragdoll.speed();
    using Mode = motion::ActiveRagdoll::Mode;

    // Muscles: staggering to keep their balance, bracing as they fall, then
    // lying there (see motion/ActiveRagdoll.h).
    m_active.step(m_world, dt);
    if (m_active.mode() == Mode::Balancing && m_active.recovered()) {
        recoverFromStagger();
        return;
    }

    m_stillTime = speed < 0.4f ? m_stillTime + dt : 0.0f;
    if (input.toggleRagdoll && m_stateTime > 0.3f)
        m_wantsUp = true;

    // (asked up, e.g. after fighting out from under someone: from a slow fall as well as flat down,
    // since a body held on the ground can sit in Falling for as long as it was pinned)
    const bool down = m_active.mode() == Mode::Down || m_active.mode() == Mode::Dead ||
                      (m_wantsUp && m_active.mode() == Mode::Falling && speed < 1.0f);
    const bool settled = m_stillTime > 1.0f || m_ragdoll.asleep();
    if (down && !stayDown && !pinned && ((m_wantsUp && speed < 2.0f && m_stateTime > 0.6f) || m_active.readyToGetUp() ||
                 (settled && m_stateTime > 2.0f)))
        startGettingUp();

    // Fell out of the world (collision not loaded yet)? Put them back on their feet.
    if (m_bones[Pelvis].position.y < -40.0f) {
        redline::log::warn("Ragdoll fell out of the world; resetting");
        teleport(glm::vec3(m_bones[Pelvis].position.x, 2.0f, m_bones[Pelvis].position.z), m_yaw);
    }
}

void Player::startGettingUp()
{
    m_ragdoll.read(m_bones);
    const BoneTransform pelvis = m_bones[Pelvis];

    // Stand up facing the way the head was pointing (or the hips, if sitting up).
    glm::vec3 dir = m_bones[Head].position - pelvis.position;
    dir.y = 0.0f;
    if (glm::length(dir) < 0.25f) {
        dir = pelvis.rotation * glm::vec3(0, 0, 1);
        dir.y = 0.0f;
    }
    if (glm::length(dir) > 1e-4f)
        m_yaw = std::atan2(dir.x, dir.z);

    // Find the ground under the hips.
    glm::vec3 feet = pelvis.position - glm::vec3(0.0f, 0.5f, 0.0f);
    const RayHit hit = m_world.castRay(pelvis.position + glm::vec3(0, 0.6f, 0), pelvis.position - glm::vec3(0, 3.0f, 0), false);
    if (hit.hit)
        feet = hit.point + glm::vec3(0.0f, 0.02f, 0.0f);

    char msg[128];
    std::snprintf(msg, sizeof msg, "Getting up after %.1f s", double(m_stateTime));
    redline::log::info(msg);
    m_active.stop();
    m_mocapGetUp = motion::planGetUp(m_bones, m_rig, feet.y - 0.02f, uint32_t(m_time * 7.0f), m_getUp);
    if (m_mocapGetUp) {
        m_getUp.rate = 1.6f; // the player gets up briskly
        m_yaw = m_getUp.yaw;
        // Stand where the clip ends, if there's ground there.
        const glm::vec3 at = m_getUp.feet;
        const RayHit g = m_world.castRay(at + glm::vec3(0, 1.0f, 0), at - glm::vec3(0, 2.0f, 0), false);
        if (g.hit && std::abs(g.point.y - feet.y) < 0.6f)
            feet = g.point + glm::vec3(0.0f, 0.02f, 0.0f);
        else
            m_getUp.feet = feet;
        m_getUp.feet.y = feet.y - 0.02f;
    }
    m_rig.worldToPose(m_bones, m_getUpFrom);
    m_getUpPelvisFrom = pelvis.position;
    m_ragdoll.deactivate();
    m_controller.teleport(feet);
    m_horizontalVelocity = glm::vec3(0.0f);
    m_state = State::GettingUp;
    m_stateTime = 0.0f;
    m_staggerGuard = std::max(m_staggerGuard, 1.5f); // a moment on his feet before the next one can floor him
}

void Player::stepGettingUp(float dt)
{
    constexpr float kDuration = 1.1f;
    const float t = m_stateTime / kDuration;

    // Keep the (invisible) body standing on the ground meanwhile.
    glm::vec3 v(0.0f, m_world.gravity().y * dt, 0.0f);
    if (m_controller.onGround())
        v.y = 0.0f;
    m_controller.update(dt, v);

    // Limbs come in first, then the hips rise.
    m_loco = LocomotionState{};
    m_loco.time = m_time;
    const HumanoidPose stand = locomotionPose(m_loco);
    if (m_mocapGetUp) {
        if (motion::stepGetUp(m_getUp, m_rig, stand, dt, m_bones)) {
            m_controller.teleport(m_getUp.feet + glm::vec3(0.0f, 0.02f, 0.0f));
            m_state = State::OnFoot;
            m_stateTime = 0.0f;
        }
        return;
    }
    const float limbs = smooth01(t / 0.55f);
    const float rise = smooth01((t - 0.15f) / 0.85f);
    std::array<BoneTransform, BoneCount> target;
    const glm::quat facing = yawRotation(m_yaw);
    m_rig.poseToWorld(stand, m_controller.position(), facing, target);

    HumanoidPose blended = blendPoses(m_getUpFrom, stand, limbs);
    // The pelvis is placed in the world directly.
    blended.local[Pelvis] = glm::slerp(m_getUpFrom.local[Pelvis], target[Pelvis].rotation, rise);
    const glm::vec3 pelvisPos = glm::mix(m_getUpPelvisFrom, target[Pelvis].position, rise);
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        if (parent < 0) {
            m_bones[size_t(b)] = {pelvisPos, glm::normalize(blended.local[Pelvis])};
        } else {
            const BoneTransform& p = m_bones[size_t(parent)];
            m_bones[size_t(b)].position = p.position + p.rotation * m_rig.restOffset(b);
            m_bones[size_t(b)].rotation = glm::normalize(p.rotation * blended.local[size_t(b)]);
        }
    }

    if (t >= 1.0f) {
        m_state = State::OnFoot;
        m_stateTime = 0.0f;
    }
}

} // namespace sandbox
