#include "Player.h"
#include "motion/BodyFit.h"
#include "motion/Chill.h"

#include "motion/ClimbAboard.h"
#include "motion/Matching.h"
#include "Cars.h"
#include "motion/Activities.h"
#include "stealth/StealthPoses.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;

float sinkSpeedScale(float sink, float mud)
{
    const float d = std::clamp(sink, 0.0f, 1.2f);
    return (1.0f / (1.0f + 1.8f * d)) * (1.0f - 0.35f * std::clamp(mud, 0.0f, 1.0f));
}

float wadeSpeedScale(float depth)
{
    const float d = std::clamp(depth - 0.12f, 0.0f, 1.4f);
    return 1.0f / (1.0f + 1.9f * d + 1.6f * d * d);
}

namespace {

constexpr float kPi = 3.14159265f;

// Movement, tuned to feel like a person rather than a floating camera.
constexpr float kWalkSpeed = 1.5f;     // m/s, a stroll
constexpr float kJogSpeed = 3.6f;      // default pace
constexpr float kSprintSpeed = 6.8f;   // flat out
constexpr float kGroundAccel = 13.0f;  // m/s² speeding up
constexpr float kGroundBrake = 18.0f;  // m/s² slowing down
constexpr float kMatchedBrake = 9.0f;  // m/s² slowing down with motion matching on, at most (a jog stops in 0.4-1.4 s,
constexpr float kMatchedSoftBrake = 2.5f; // ...at least; in between it follows the captured stop)
constexpr float kAirControl = 2.5f;    // m/s² of steering in the air
constexpr float kJumpSpeed = 4.3f;     // m/s up: about a 0.9 m jump
constexpr float kTurnRate = 11.0f;     // how quickly the body turns to face where it goes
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

void Player::startStagger()
{
    m_ragdoll.activate(m_bones, velocity());
    m_controller.park(m_controller.position());
    LocomotionState still = m_loco;
    still.speed = 0.0f;
    still.grounded = true;
    m_active.allowGrabs = fightStance.mode == fight::Stance::Mode::Off;
    m_active.start(m_yaw, locomotionPose(still), 0x5EEDu);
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
    m_hitSpeed = 0.0f;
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
    case State::OnFoot: {
        // Dazed after a hard hit (a car, a long fall): he weaves, can't sprint and
        // goes slower for a few seconds, easing off as his head clears.
        const BodyMods own = body;
        if (m_dazed > 0.0f) {
            m_dazed = std::max(0.0f, m_dazed - dt);
            const float d = std::clamp(m_dazed / 2.0f, 0.0f, 1.0f);
            body.stagger = std::max(body.stagger, 0.85f * d);
            body.canSprint = body.canSprint && d < 0.25f;
            body.speed *= 1.0f - 0.4f * d;
        }
        if (shoulderCarry) {
            // A carcass on his shoulders: a slow, heavy walk.
            const float h = std::clamp(shoulderCarryKg / 80.0f, 0.3f, 1.4f);
            body.canSprint = false;
            body.canJump = false;
            body.speed *= 0.62f - 0.08f * h; // a big buck: under 2 m/s, a walk not a jog
        }
        stepOnFoot(input, dt);
        body = own;
        break;
    }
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

void Player::placeSeated(const glm::vec3& hips, const glm::quat& rotation)
{
    // poseToWorld stands the body on its feet, so put the feet where the hips land in the seat.
    const glm::vec3 feet = hips - rotation * m_rig.restJoint(Pelvis);
    m_rig.poseToWorld(seatedPose(), feet, rotation, m_bones);
}

void Player::sitIn(const glm::vec3& hips, const glm::quat& carRotation)
{
    if (m_state != State::InCar)
        return;
    placeSeated(hips, carRotation);
    // Keep the capsule near the car (it's out of the way, below the street).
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

void Player::snagFoot(int side, float seconds)
{
    if (m_state != State::Ragdoll)
        return;
    m_snagSide = side == 0 ? 0 : 1;
    m_snagTime = seconds;
    snagAt = m_snagSide == 0 ? m_rideFootL : m_rideFootR;
    redline::log::info(std::string("Foot caught on the bike (") + (m_snagSide == 0 ? "left" : "right") + ")");
}

void Player::rideBike(const BikeRide& r)
{
    using namespace redline::physics;
    if (m_state != State::InCar)
        return;
    m_rideFootL = r.footL;
    m_rideFootR = r.footR;
    // The upper body: seated, tipped forward from the hips toward the bars, head up to see the road.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0};
    const float seatedTip = glm::radians(18.0f + 42.0f * r.crouch + 12.0f * r.standing);
    const float tip = seatedTip + (glm::radians(4.0f + 26.0f * r.crouch) - seatedTip) * r.upright;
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

void Player::exitCar(const glm::vec3& feet, float yaw, const glm::vec3& carVelocity)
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
    teleport(feet, yaw);
}

void Player::ejectFromCar(const glm::vec3& hips, const glm::quat& carRotation, const glm::vec3& velocity)
{
    placeSeated(hips, carRotation);
    m_state = State::OnFoot;
    redline::log::info("Thrown through the windscreen");
    startRagdoll(velocity);
}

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
    // Breathing: every other cycle, as the right arm comes out of the water,
    // the face turns with the body's roll toward that side until the mouth
    // clears the surface, then back down as the arm comes over.
    const bool breathCycle = (int(std::floor(stroke / 6.2831853f)) & 1) == 0;
    const float bw = (a - 0.8f * 3.1415927f) / 3.1415927f; // 0..1 over the window
    const float breathe = breathCycle && bw > 0.0f && bw < 1.0f ? std::sin(bw * 3.1415927f) : 0.0f;
    c.local[Head] = rx(-0.55f + 0.2f * breathe) * ry(-roll * 0.6f - 1.15f * breathe);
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

namespace {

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

void Player::clamberOver(const std::array<glm::vec3, 4>& path, float seconds, bool low)
{
    if (m_state != State::OnFoot)
        return;
    m_clamberPath = path;
    m_clamberSeconds = std::max(seconds, 0.3f);
    m_clamberLow = low;
    m_clamberT = 0.0f;
    m_horizontalVelocity = glm::vec3(0.0f);
    const glm::vec3 d = path[3] - path[0];
    if (glm::length(glm::vec2(d.x, d.z)) > 0.1f)
        m_yaw = std::atan2(d.x, d.z);
    m_blendFrom = m_bones; // ease from the step he was in
    m_recoverBlend = 0.0f;
    m_matcher.reset();
    redline::log::info(low ? "Sliding over a car" : "Climbing over a car");
}

// Over a car: the feet follow the path in three legs (up, across, down), the
// body goes through the moves of a real clamber or a bonnet slide.
void Player::stepClamber(float dt)
{
    using namespace redline::physics;
    m_clamberT += dt / m_clamberSeconds;
    const float t = std::min(m_clamberT, 1.0f);
    const auto& P = m_clamberPath;
    const float a = m_clamberLow ? 0.3f : 0.45f, b = m_clamberLow ? 0.75f : 0.7f;
    glm::vec3 feet;
    if (t < a) {
        // Up: hands on, weight on them, a knee (or a hip) up onto it; the rise leads the step in.
        const float u = t / a;
        feet = glm::mix(P[0], P[1], glm::vec3(smooth01(u * 0.8f), smooth01(u), smooth01(u * 0.8f)));
        feet.y = glm::mix(P[0].y, P[1].y, smooth01(std::min(u * 1.25f, 1.0f)));
    } else if (t < b) {
        feet = glm::mix(P[1], P[2], smooth01((t - a) / (b - a)));
    } else {
        // Off the far side: out first, then down (a short drop, knees taking it).
        const float u = (t - b) / (1.0f - b);
        feet = glm::mix(P[2], P[3], glm::vec3(smooth01(std::min(u * 1.6f, 1.0f)), u * u, smooth01(std::min(u * 1.6f, 1.0f))));
    }
    m_controller.teleport(feet);
    auto rx = [](float v) { return glm::angleAxis(v, glm::vec3(1, 0, 0)); };
    auto rz = [](float v) { return glm::angleAxis(v, glm::vec3(0, 0, 1)); };
    auto ry = [](float v) { return glm::angleAxis(v, glm::vec3(0, 1, 0)); };
    auto bump = [](float x, float lo, float hi) { // 0 outside [lo,hi], 1 in the middle
        if (x <= lo || x >= hi)
            return 0.0f;
        return std::sin((x - lo) / (hi - lo) * 3.1415927f);
    };
    HumanoidPose pose;
    float turn = 0.0f; // the body turned off the way he's going (a slide goes over on one hip)
    if (m_clamberLow) {
        // Bonnet slide: two steps in, the left hip goes onto the panel, the left hand plants,
        // the legs swing across together, off on the far side and away.
        const float on = bump(t, 0.12f, 0.92f), sit = std::clamp(on * 1.4f, 0.0f, 1.0f);
        turn = 1.25f * sit;
        pose.local[Spine] = rx(0.25f * sit) * rz(0.18f * sit);
        pose.local[Chest] = rx(0.1f * sit);
        pose.local[ThighL] = rx(-1.35f * sit) * rz(-0.12f * sit);
        pose.local[ThighR] = rx(-1.2f * sit) * rz(0.05f * sit);
        pose.local[ShinL] = rx(0.9f * sit);
        pose.local[ShinR] = rx(0.75f * sit);
        // The left hand flat on the bonnet behind the hip, the right out for balance.
        pose.local[UpperArmL] = rz(0.35f * sit) * rx(0.45f * sit);
        pose.local[ForeArmL] = rx(-0.2f * sit);
        pose.local[UpperArmR] = rz(-0.9f * sit) * rx(-0.4f * sit);
        pose.local[ForeArmR] = rx(-0.6f * sit);
        pose.local[Head] = ry(-0.9f * sit); // eyes on where he's going
    } else {
        // Roof clamber: reach and plant both hands, the right knee comes up onto the roof,
        // then crouched across on hands and feet, then a sit and push off the far edge.
        const float reach = bump(t, 0.0f, 0.55f), knee = bump(t, 0.15f, 0.55f), cross = bump(t, 0.4f, 0.8f),
                    off = bump(t, 0.68f, 1.0f);
        pose.local[Spine] = rx(0.55f * reach + 0.45f * cross + 0.1f * off);
        pose.local[Chest] = rx(0.25f * reach + 0.2f * cross);
        pose.local[Head] = rx(-0.35f * (reach + cross));
        const glm::quat armDown = rx(-0.95f * reach - 0.6f * cross + 0.35f * off);
        pose.local[UpperArmL] = armDown * rz(0.12f);
        pose.local[UpperArmR] = armDown * rz(-0.12f);
        pose.local[ForeArmL] = rx(-0.35f * reach);
        pose.local[ForeArmR] = rx(-0.35f * reach);
        pose.local[ThighR] = rx(-1.55f * knee - 1.2f * cross - 1.0f * off);
        pose.local[ShinR] = rx(1.9f * knee + 1.7f * cross + 0.6f * off);
        pose.local[ThighL] = rx(-0.35f * knee - 1.2f * cross - 0.7f * off);
        pose.local[ShinL] = rx(0.6f * knee + 1.7f * cross + 0.5f * off);
    }
    // Crouched on the roof the hips sit low over the knees: the drawn body drops with the crouch.
    glm::vec3 drawn = feet;
    if (!m_clamberLow)
        drawn.y -= 0.48f * bump(t, 0.4f, 0.8f) + 0.22f * bump(t, 0.15f, 0.55f) + 0.25f * bump(t, 0.68f, 1.0f);
    m_rig.poseToWorld(pose, drawn, yawRotation(m_yaw + turn), m_bones);
    if (m_recoverBlend < 1.0f) {
        m_recoverBlend = std::min(1.0f, m_recoverBlend + dt / 0.2f);
        const float w = smooth01(m_recoverBlend);
        for (int i = 0; i < BoneCount; ++i) {
            m_bones[size_t(i)].position = glm::mix(m_blendFrom[size_t(i)].position, m_bones[size_t(i)].position, w);
            m_bones[size_t(i)].rotation = glm::slerp(m_blendFrom[size_t(i)].rotation, m_bones[size_t(i)].rotation, w);
        }
    }
    if (m_clamberT >= 1.0f) {
        // Down: ease back into his step, carrying a little pace on the way he went.
        m_clamberT = -1.0f;
        m_blendFrom = m_bones;
        m_recoverBlend = 0.0f;
        m_horizontalVelocity = glm::vec3(std::sin(m_yaw), 0.0f, std::cos(m_yaw)) * 1.2f;
    }
}

void Player::stepOnFoot(const PlayerInput& input, float dt)
{
    if (m_clamberT >= 0.0f) {
        stepClamber(dt);
        return;
    }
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
    // Deep snow and mud: every step has to be pulled out (knee-deep snow
    // about halves his pace, waist-deep leaves a third; thick mud ~two thirds).
    maxSpeed *= sinkSpeedScale(footSink, mud);
    // Wading: the water pushes back on every stride.
    maxSpeed *= wadeSpeedScale(wadeDepth);
    // A heavy bag in one hand: a shorter, heavier stride (30 kg about 0.9x).
    if (handBag)
        maxSpeed *= 1.0f - 0.1f * std::clamp(handBagKg / 30.0f, 0.0f, 1.5f);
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
    // Left alone ("chilling", reference footage): after a while he finds
    // something to lean on, sits down with his phone or stands easy, arms
    // folded. Anything at all brings him straight back.
    {
        const bool quiet = amount <= 0.05f && !aiming && phoneRaise <= 0.0f && emote.emote < 0 &&
                           gearHold.pose == gear::HoldPose::None && fightStance.mode == fight::Stance::Mode::Off &&
                           grounded && !m_crouched && m_takedown <= 0.0f && !handBag && !shoulderCarry && wadeDepth < 0.15f &&
                           footSink < 0.1f && body.stagger <= 0.0f && !body.frozen && glm::length(fightDrive) < 0.01f &&
                           glm::length(glm::vec2(m_horizontalVelocity.x, m_horizontalVelocity.z)) < 0.8f;
        m_stillFor = quiet ? m_stillFor + dt : 0.0f;
        if (!quiet) {
            m_chillSpot.pose = motion::Chill::None;
            m_chillBlend = std::max(0.0f, m_chillBlend - dt / 0.25f);
        } else if (chillAfter >= 0.0f && m_stillFor >= chillAfter && m_chillSpot.pose == motion::Chill::None && m_chillBlend <= 0.0f) {
            const bool canSit = chillCanSit && mud < 0.2f && footSink < 0.02f;
            m_chillSpot = motion::findChillSpot(m_world, m_controller.position(), m_yaw, m_rig, canSit,
                                                uint32_t(m_time * 7.0f) ^ 0x51CEu);
            m_chillTime = 0.0f;
            redline::log::info(std::string("Chilling: ") + motion::chillName(m_chillSpot.pose));
        }
        if (m_chillSpot.pose != motion::Chill::None) {
            // A step or two over to the spot, turning to face the right way, as it eases in.
            glm::vec3 to = m_chillSpot.feet - m_controller.position();
            to.y = 0.0f;
            const float d = glm::length(to);
            if (d > 0.04f && m_chillBlend < 1.0f)
                target = to / d * std::min(0.9f, d * 3.0f);
            const float diff = wrapAngle(m_chillSpot.yaw - m_yaw);
            m_yaw = wrapAngle(m_yaw + diff * std::min(1.0f, 3.0f * dt));
            if (d < 0.12f || m_chillBlend > 0.0f)
                m_chillBlend = std::min(1.0f, m_chillBlend + dt / 1.2f);
            m_chillTime += dt;
        }
    }
    // Stopping on foot carries a step or two of momentum when the body moves by
    // motion matching (a real stop: plant, settle), not a dead halt.
    const float brake = m_matchBlend > 0.5f && !aiming && !m_crouched ? kMatchedBrake : kGroundBrake;
    float accel = !grounded ? kAirControl : glm::length(fightDrive) > 0.01f ? 40.0f : amount > 0.05f ? kGroundAccel : brake;
    if (grounded && footGrip < 1.0f)
        accel = std::min(accel, std::max(footGrip, 0.05f) * 9.81f * 1.1f); // on ice: you shuffle off, and slide to a stop
    const glm::vec3 before = m_horizontalVelocity;
    m_horizontalVelocity = moveToward(m_horizontalVelocity, target, accel * dt);
    if (grounded && footGrip >= 1.0f && amount <= 0.05f && m_matchBlend > 0.5f && !aiming && !m_crouched && m_matcher.started() &&
        glm::length(fightDrive) < 0.01f && glm::length(before) > 0.05f) {
        // Letting go of the stick: the stop follows the captured one (a step or
        // two to plant and settle), slowing at 2.5-9 m/s² whatever the capture does.
        if (const auto* db = motion::matchingDatabase()) {
            const glm::vec3 own = m_matcher.rootVelocity(*db);
            const float was = glm::length(before);
            const float speed = std::clamp(glm::length(glm::vec2(own.x, own.z)), std::max(0.0f, was - kMatchedBrake * dt),
                                           std::max(0.0f, was - kMatchedSoftBrake * dt));
            m_horizontalVelocity = before * (speed / was);
        }
    }

    // Turn the body to face the way it's going.
    float turn = 0.0f;
    float wantYaw = m_yaw; // where the body is turning to (motion matching looks ahead to it)
    if (aiming) {
        // Face the aim and strafe.
        const float diff = wrapAngle(faceYaw - m_yaw);
        wantYaw = faceYaw;
        turn = diff * std::min(1.0f, kAimTurnRate * dt);
        m_yaw = wrapAngle(m_yaw + turn);
        turn *= 0.2f; // no leaning into a strafe
    } else if (amount > 0.05f && grounded) {
        const float desired = std::atan2(wish.x, wish.z);
        wantYaw = desired;
        const float diff = wrapAngle(desired - m_yaw);
        turn = diff * std::min(1.0f, kTurnRate * dt);
        m_yaw = wrapAngle(m_yaw + turn);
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

    m_controller.update(dt, v);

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
    // How the walk looks: a limp, drunk weaving, or the everyday walk.
    // Crouched (stealth): the motion-captured crouch walk.
    const motion::Gait upright = body.limp > 0.35f ? (body.limpLeft ? motion::Gait::HurtLegLeft : motion::Gait::HurtLeg)
                               : body.stagger > 0.4f ? motion::Gait::Drunk : motion::Gait::Normal;
    m_loco.gait = m_crouched ? motion::Gait::Crouch : upright;
    m_loco.phase = std::fmod(m_loco.phase + strideAdvance(speed * dt, speed, m_loco), 2.0f * kPi);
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

        // Everyday movement on foot: motion matching (motion/Matching.h). It
        // picks, a few times a second, the frame of real capture that best
        // continues the pose toward where Teo is headed over the next second
        // (starts, stops, plant-and-turns, veers, backing off, side steps),
        // eased in by inertialization. Limps, drunk weaving and the crouch keep
        // the cycles above, and the two hand over smoothly.
        const redline::anim::MotionDatabase* db = motion::matchingEnabled() ? motion::matchingDatabase() : nullptr;
        const bool matchable = db && upright == motion::Gait::Normal && m_crouchBlend < 0.5f && nowGrounded &&
                               glm::length(fightDrive) < 0.01f && m_takedown <= 0.0f;
        m_matchBlend += ((matchable ? 1.0f : 0.0f) - m_matchBlend) * std::min(1.0f, dt * 6.0f);
        if (db && m_matchBlend > 0.01f) {
            const float turnRate = aiming ? kAimTurnRate : kTurnRate;
            const redline::anim::DesiredTrajectory want = redline::anim::predictTrajectory(
                m_horizontalVelocity, target, amount > 0.05f ? accel : 5.0f, m_yaw, wantYaw, turnRate);
            const glm::vec3 local = glm::inverse(yawRotation(m_yaw)) * glm::vec3(actual.x - ground.x, 0.0f, actual.z - ground.z);
            // A sudden change of plan (stick flicked round, let go) looks again at once.
            const glm::vec2 goal(target.x, target.z);
            const bool flick = glm::length(goal - m_lastGoal) > 1.5f;
            m_lastGoal = goal;
            redline::physics::HumanoidPose matched;
            if (!matchable && !m_matcher.started())
                matched = pose;
            else
                m_matcher.update(*db, want, local, dt, matched, flick, m_rig.scale());
            pose = m_matchBlend >= 0.99f ? matched : blendPoses(pose, matched, m_matchBlend);
            // Footsteps (WorldAudio counts half-cycles of the phase): a step
            // lands when a foot plants in the capture.
            if (m_matcher.started() && m_matchBlend > 0.5f) {
                const auto& e = db->entry(m_matcher.current());
                for (int f = 0; f < 2; ++f) {
                    if (e.contact[f] && !m_footDown[f])
                        m_loco.phase = std::fmod((std::floor(m_loco.phase / kPi) + 1.0f) * kPi + 0.01f, 2.0f * kPi);
                    m_footDown[f] = e.contact[f];
                }
            }
        } else {
            m_matcher.reset();
        }
    }
    // Through deep snow or mud: each leg is lifted high out of it as it swings
    // through (thigh up, knee bent), and he leans into the effort.
    {
        const float sink = std::clamp(footSink / 0.5f, 0.0f, 1.0f), soft = std::clamp(mud, 0.0f, 1.0f) * 0.45f;
        // Shin- to thigh-deep water too: he lifts each foot clear rather than
        // dragging it (past the thigh the legs push through instead).
        const float wet = std::clamp((wadeDepth - 0.2f) / 0.4f, 0.0f, 1.0f) * (1.0f - 0.5f * std::clamp((wadeDepth - 0.8f) / 0.4f, 0.0f, 1.0f));
        const float deep = std::max(std::max(sink, soft), wet * 0.8f);
        const bool stepping = nowGrounded && speed > 0.2f && deep > 0.01f;
        for (int f = 0; f < 2; ++f) {
            // Swinging: the capture says the foot is up (matching), else the cycle's half.
            const bool swing = m_matchBlend > 0.5f && m_matcher.started() ? !m_footDown[f]
                                                                           : std::sin(m_loco.phase + (f == 0 ? 0.0f : kPi)) > 0.0f;
            const float want = stepping && swing ? deep : 0.0f;
            m_highStep[f] += (want - m_highStep[f]) * std::min(1.0f, dt * 9.0f);
            if (m_highStep[f] > 0.002f) {
                using namespace redline::physics;
                const size_t thigh = f == 0 ? ThighL : ThighR, shin = f == 0 ? ShinL : ShinR;
                pose.local[thigh] = pose.local[thigh] * glm::angleAxis(-0.55f * m_highStep[f], glm::vec3(1.0f, 0.0f, 0.0f));
                pose.local[shin] = pose.local[shin] * glm::angleAxis(0.85f * m_highStep[f], glm::vec3(1.0f, 0.0f, 0.0f));
            }
        }
        if (stepping)
            pose.local[redline::physics::Spine] =
                pose.local[redline::physics::Spine] * glm::angleAxis(0.14f * deep, glm::vec3(1.0f, 0.0f, 0.0f));
    }
    // A bag by its handles: that arm hangs nearly straight and a little out
    // from the hip with the weight (it barely swings), the shoulder drops,
    // he leans away to balance it; the bag itself swings like a pendulum
    // with each step. A gun out moves it to the left hand.
    {
        const int side = handBagGunOut ? -1 : 1;
        if (side != m_bagSide && m_bagBlend < 0.05f)
            m_bagSide = side;
        const float want = handBag && side == m_bagSide && m_state == State::OnFoot ? 1.0f : 0.0f;
        m_bagBlend += (want - m_bagBlend) * std::min(1.0f, dt * 7.0f);
        // Pendulum (about a 0.8 m hang): kicked forward and back by the stride.
        const float kick = speed > 0.2f ? std::sin(m_loco.phase * 2.0f) * 2.2f * std::min(speed, 4.0f) : 0.0f;
        m_bagSwingVel += (-12.0f * m_bagSwing - 2.2f * m_bagSwingVel + kick) * dt;
        m_bagSwing = std::clamp(m_bagSwing + m_bagSwingVel * dt, -0.6f, 0.6f);
        if (m_bagBlend > 0.002f) {
            using namespace redline::physics;
            const float b = m_bagBlend, heavy = std::clamp(handBagKg / 30.0f, 0.3f, 1.3f);
            const float s = float(m_bagSide);
            const size_t upper = m_bagSide > 0 ? UpperArmR : UpperArmL, fore = m_bagSide > 0 ? ForeArmR : ForeArmL;
            const glm::quat hang = glm::angleAxis(-s * (0.14f + 0.06f * heavy), glm::vec3(0, 0, 1)) *
                                   glm::angleAxis(0.12f * m_bagSwing, glm::vec3(1, 0, 0));
            pose.local[upper] = glm::slerp(pose.local[upper], hang, 0.85f * b);
            pose.local[fore] = glm::slerp(pose.local[fore], glm::angleAxis(-0.06f, glm::vec3(1, 0, 0)), 0.85f * b);
            pose.local[Spine] = pose.local[Spine] * glm::angleAxis(-s * 0.05f * heavy * b, glm::vec3(0, 0, 1));
            pose.local[Chest] = pose.local[Chest] * glm::angleAxis(-s * 0.035f * heavy * b, glm::vec3(0, 0, 1));
        }
    }
    // A carcass over his shoulders: the springs that rock it, pushed by his
    // steps, his turns and his speeding up or slowing down.
    {
        const float want = shoulderCarry && m_state == State::OnFoot ? 1.0f : 0.0f;
        m_carry.blend += (want - m_carry.blend) * std::min(1.0f, dt * 5.0f);
        const float turn = dt > 0.0f ? wrapAngle(m_yaw - m_carryLastYaw) / dt : 0.0f;
        const float accel = dt > 0.0f ? (speed - m_carryLastSpeed) / dt : 0.0f;
        m_carryLastYaw = m_yaw;
        m_carryLastSpeed = speed;
        m_carry.lift = shoulderCarry ? shoulderCarryLift : 1.0f;
        if (m_carry.blend > 0.002f)
            m_carry.step(dt, speed, m_loco.phase, std::clamp(turn, -4.0f, 4.0f), std::clamp(accel, -8.0f, 8.0f), shoulderCarryKg);
    }
    // Waist-deep water: the arms come up out of it, elbows bent, hands just
    // over the surface, swaying to keep his balance; he leans into the push.
    {
        const float want = m_state == State::OnFoot && nowGrounded ? std::clamp((wadeDepth - 0.75f) / 0.35f, 0.0f, 1.0f) : 0.0f;
        m_wadeArms += (want - m_wadeArms) * std::min(1.0f, dt * 4.0f);
        if (m_wadeArms > 0.002f) {
            using namespace redline::physics;
            const float a = m_wadeArms, rock = std::sin(m_loco.phase) * 0.12f * std::min(speed, 1.5f);
            auto toward = [&](size_t b, const glm::quat& q) { pose.local[b] = glm::slerp(pose.local[b], q, a); };
            toward(UpperArmL, glm::angleAxis(0.8f + rock, glm::vec3(0, 0, 1)) * glm::angleAxis(-0.65f, glm::vec3(1, 0, 0)));
            toward(UpperArmR, glm::angleAxis(-0.8f + rock, glm::vec3(0, 0, 1)) * glm::angleAxis(-0.65f, glm::vec3(1, 0, 0)));
            toward(ForeArmL, glm::angleAxis(-1.45f, glm::vec3(1, 0, 0)) * glm::angleAxis(0.25f, glm::vec3(0, 0, 1)));
            toward(ForeArmR, glm::angleAxis(-1.45f, glm::vec3(1, 0, 0)) * glm::angleAxis(-0.25f, glm::vec3(0, 0, 1)));
            if (speed > 0.2f)
                pose.local[Spine] = pose.local[Spine] * glm::angleAxis(0.12f * a, glm::vec3(1, 0, 0));
        }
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
    // Chilling: the settled pose eases in over whatever the stand was doing.
    if (m_chillBlend > 0.0f && m_chillSpot.pose != motion::Chill::None) {
        const float w = smooth01(m_chillBlend);
        pose = blendPoses(pose, motion::chillPose(m_chillSpot, m_chillTime, 0x51CEu, m_rig, m_controller.position(),
                                                  yawRotation(m_yaw)),
                          w);
    }
    // Runtime retargeting: the clips' arms kept out of his own torso (motion/BodyFit.h).
    motion::fitPoseToBody(pose, m_rig);
    // The fireman's carry: bent into the load, both hands on its legs.
    if (m_carry.blend > 0.002f)
        motion::shoulderCarryPose(pose, m_rig, m_controller.position(), yawRotation(m_yaw), m_carry, shoulderCarryKg,
                                  smooth01(m_carry.blend));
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
    motion::limitNeck(pose); // (emotes are deliberate: they go on after the limit)
    if (m_cameraMode != 0)
        motion::applyPhoneCamera(m_cameraMode, selfiePose, m_time, phoneCameraAt, m_rig, pose, m_controller.position(),
                                 yawRotation(m_yaw), m_cameraBlend);
    motion::applyEmote(emote, m_rig, pose, m_controller.position(), yawRotation(m_yaw));
    if (m_matchBlend > 0.5f && m_matcher.started()) {
        // Planted feet stay planted (leg IK), whatever the arms are doing on top.
        if (const auto* db = motion::matchingDatabase())
            m_matcher.lockFeet(*db, m_rig, pose, m_controller.position(), yawRotation(m_yaw), dt);
    }
    m_rig.poseToWorld(pose, m_controller.position(), yawRotation(m_yaw), m_bones);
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

void Player::startRagdoll(const glm::vec3& velocity)
{
    m_clamberT = -1.0f; // knocked off a car he was climbing over
    char msg[128];
    std::snprintf(msg, sizeof msg, "Ragdoll (moving at %.1f m/s)", double(glm::length(velocity)));
    redline::log::info(msg);
    m_ragdoll.activate(m_bones, velocity);
    m_hitSpeed = glm::length(velocity);
    m_active.allowGrabs = fightStance.mode == fight::Stance::Mode::Off;
    m_active.startFalling(m_yaw, 0x5EEDu);
    // Hit hard (a truck, a car at speed): he lies there a moment longer before he moves.
    m_active.setStayDown(hardHit() ? 1.6f : 1.0f);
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
    // lying there (see motion/ActiveRagdoll.h). A gun out: the arm stays on target.
    m_active.aiming = aimWhileDown && !m_active.dead() && !pinned;
    m_active.aimAt = downAimAt;
    m_active.step(m_world, dt);
    if (m_snagTime > 0.0f) {
        // The caught foot is held to the pedal (a stiff spring, damped): the body swings
        // round it; stretched too far, or the moment's past, it tears free.
        m_snagTime -= dt;
        const int foot = m_snagSide == 0 ? FootL : FootR;
        const glm::vec3 at = m_ragdoll.boneTransform(foot).position;
        const glm::vec3 stretch = snagAt - at;
        if (glm::length(stretch) > 0.55f * m_rig.scale()) {
            m_snagTime = 0.0f;
            redline::log::info("Foot tore free of the bike");
        } else {
            glm::vec3 f = stretch * 4200.0f - m_ragdoll.velocity(foot) * 140.0f;
            const float most = 1400.0f; // about two body weights through the ankle
            if (glm::length(f) > most)
                f *= most / glm::length(f);
            m_ragdoll.addForce(foot, f);
        }
    }
    if (m_active.aiming) {
        // The weapon's hold, read off the arm as it is (Combat fires from it).
        const BoneTransform& fore = m_bones[ForeArmR];
        const glm::vec3 palm = fore.position + fore.rotation * glm::vec3(0.0f, -combat::kPalmAlongForearm * m_rig.scale(), 0.0f);
        const glm::quat inv = glm::inverse(yawRotation(m_yaw));
        glm::vec3 dir = downAimAt - palm;
        dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : fore.rotation * glm::vec3(0, -1, 0);
        // Where the arm actually points, pulled toward the target only as far as the wrist turns.
        const glm::vec3 arm = fore.rotation * glm::vec3(0.0f, -1.0f, 0.0f);
        const glm::vec3 aim = glm::dot(arm, dir) > 0.8f ? dir : glm::normalize(arm + dir);
        weaponHold.forwardModel = inv * aim;
        weaponHold.upModel = inv * glm::normalize(fore.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
        weaponHold.gripModel = inv * (palm - feet());
        weaponHold.aiming = true;
        weaponHold.posed = true;
    }
    if (m_active.mode() == Mode::Balancing && m_active.recovered()) {
        recoverFromStagger();
        return;
    }

    m_stillTime = speed < 0.4f ? m_stillTime + dt : 0.0f;
    if (input.toggleRagdoll && m_stateTime > 0.3f)
        m_wantsUp = true;

    const bool down = m_active.mode() == Mode::Down || m_active.mode() == Mode::Dead;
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
        // The player gets up briskly; after a hard hit, slowly (hands and knees,
        // head down, a knee up: down to standing in about three seconds).
        m_getUp.rate = hardHit() ? 1.2f : 1.6f;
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
    if (hardHit()) {
        // Up, but his head's still ringing: the first steps wander.
        m_dazed = std::clamp(1.5f + (m_hitSpeed - kHardHit) * 0.25f, 1.5f, 4.0f);
        m_staggerGuard = std::max(m_staggerGuard, 3.0f);
        char hurt[96];
        std::snprintf(hurt, sizeof hurt, "Getting up hurt (thrown at %.1f m/s)", double(m_hitSpeed));
        redline::log::info(hurt);
    }
    m_hitSpeed = 0.0f;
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
