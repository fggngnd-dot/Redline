#include "Motorbike.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/MotorcycleController.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>

#include <algorithm>
#include <cmath>

namespace deck::tokyo {
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
constexpr float kMass = 160.0f;
constexpr float kRake = 0.454f; // 26 degrees
constexpr float kLeanMost = 0.80f;
// Crank to rear wheel, first to fourth: 160 km/h at 9,000 rpm in top.
constexpr float kGears[4] = {17.4f, 11.0f, 8.2f, 6.6f};
// Nm at the crank: a small twin has little below 4,000 and lives at 7,500.
float torqueAt(float rpm)
{
    const float x = rpm / 1000.0f;
    static constexpr float k[][2] = {{0.0f, 9.0f}, {2.0f, 14.0f}, {4.0f, 19.0f}, {6.0f, 22.5f}, {7.5f, 24.0f}, {9.0f, 22.2f}, {9.6f, 12.0f}, {10.2f, 0.0f}};
    for (size_t i = 0; i + 1 < std::size(k); ++i)
        if (x < k[i + 1][0])
            return glm::mix(k[i][1], k[i + 1][1], (x - k[i][0]) / (k[i + 1][0] - k[i][0]));
    return 0.0f;
}
} // namespace

struct Motorbike::Rig {
    JPH::Ref<JPH::VehicleConstraint> constraint;
    JPH::Ref<JPH::VehicleCollisionTester> tester;
    JPH::MotorcycleController* controller = nullptr;
    std::array<JPH::WheelSettingsWV*, 2> wheels{};
};

Motorbike::Motorbike(redline::physics::PhysicsWorld& physics, const glm::vec3& at, float yaw, const Tune& tune) : m_physics(physics), m_rig(std::make_unique<Rig>()), m_tune(tune)
{
    // The machine and whoever is on it, as one body; its weight 0.62 m up.
    const float top = 1.42f, bottom = 0.20f;
    const JPH::RefConst<JPH::Shape> box = JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, 0.5f * (top + bottom), 0), JPH::Quat::sIdentity(),
                                                                              new JPH::BoxShape(JPH::Vec3(0.24f, 0.5f * (top - bottom), 0.86f), 0.04f)).Create().Get();
    const JPH::RefConst<JPH::Shape> shape = JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0, 0.62f, -0.06f) - box->GetCenterOfMass(), box).Create().Get();
    JPH::BodyCreationSettings bs(shape, toJolt(at), toJolt(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), JPH::EMotionType::Dynamic, redline::physics::Layers::Moving);
    const float total = kMass + tune.rider;
    bs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    bs.mMassPropertiesOverride.mMass = total;
    bs.mFriction = 0.42f; // footrests and handlebar on asphalt
    bs.mRestitution = 0.05f;
    bs.mLinearDamping = 0.0f;
    bs.mAngularDamping = 0.05f;
    bs.mMotionQuality = JPH::EMotionQuality::LinearCast;
    bs.mUserData = uint64_t(total * 1000.0f);
    m_body = physics.bodies().CreateAndAddBody(bs, JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vc;
    vc.mUp = JPH::Vec3::sAxisY();
    vc.mForward = JPH::Vec3::sAxisZ();
    vc.mMaxPitchRollAngle = kPi;
    for (int k = 0; k < 2; ++k) {
        const bool front = k == 0;
        const float r = front ? kFront : kRear, hz = front ? 2.1f : 2.4f, travel = front ? 0.10f : 0.07f, sag = kG / (kTau * hz * kTau * hz);
        const float least = 0.02f, most = least + travel + sag, rest = std::clamp(most - sag, least + 0.005f, most - 0.002f);
        const JPH::Vec3 dir = front ? JPH::Vec3(0, -1, std::tan(kRake)).Normalized() : JPH::Vec3(0, -1, 0);
        JPH::Ref<JPH::WheelSettingsWV> w = new JPH::WheelSettingsWV;
        w->mPosition = JPH::Vec3(0, r, (front ? 0.5f : -0.5f) * kWheelbase) - dir * rest;
        w->mSuspensionDirection = dir;
        w->mSteeringAxis = front ? -dir : JPH::Vec3(0, 1, 0);
        w->mWheelUp = JPH::Vec3(0, 1, 0);
        w->mWheelForward = JPH::Vec3(0, 0, 1);
        w->mSuspensionMinLength = least;
        w->mSuspensionMaxLength = most;
        w->mSuspensionSpring.mFrequency = hz;
        w->mSuspensionSpring.mDamping = 0.5f;
        w->mRadius = r;
        w->mWidth = front ? 0.070f : 0.078f;
        w->mMaxSteerAngle = front ? kLock : 0.0f;
        w->mMaxBrakeTorque = 0.0f;
        w->mMaxHandBrakeTorque = 0.0f;
        w->mInertia = 11.0f * r * r * 0.7f;
        w->mAngularDamping = 0.02f;
        m_rig->wheels[size_t(k)] = w.GetPtr();
        vc.mWheels.push_back(JPH::Ref<JPH::WheelSettings>(w.GetPtr()));
    }
    JPH::Ref<JPH::MotorcycleControllerSettings> cs = new JPH::MotorcycleControllerSettings;
    // Never in gear as far as Jolt knows: the drive is put down at the rear tyre in drive().
    cs->mEngine.mMaxTorque = 1.0f;
    cs->mEngine.mMinRPM = 0.0f;
    cs->mEngine.mMaxRPM = 3000.0f;
    cs->mEngine.mInertia = 0.05f;
    cs->mTransmission.mMode = JPH::ETransmissionMode::Manual;
    cs->mTransmission.mGearRatios = {1.0f};
    cs->mTransmission.mReverseGearRatios = {-1.0f};
    cs->mTransmission.mClutchStrength = 1.0f;
    cs->mDifferentials.resize(1);
    cs->mDifferentials[0].mLeftWheel = -1;
    cs->mDifferentials[0].mRightWheel = 1;
    cs->mDifferentials[0].mDifferentialRatio = 1.0f;
    vc.mController = cs;
    {
        JPH::BodyLockWrite lock(physics.system().GetBodyLockInterface(), m_body);
        m_rig->constraint = new JPH::VehicleConstraint(lock.GetBody(), vc);
    }
    m_rig->controller = static_cast<JPH::MotorcycleController*>(m_rig->constraint->GetController());
    m_rig->controller->GetTransmission().Set(0, 0.0f);
    m_rig->controller->EnableLeanController(false);
    m_rig->controller->EnableLeanSteeringLimit(false); // drive() knows how far to turn it
    m_rig->constraint->SetCombineFriction([](JPH::uint, float&, float&, const JPH::Body&, const JPH::SubShapeID&) {});
    m_rig->tester = new JPH::VehicleCollisionTesterCastCylinder(redline::physics::Layers::Moving, 1.0f);
    m_rig->constraint->SetVehicleCollisionTester(m_rig->tester);
    physics.system().AddConstraint(m_rig->constraint);
    physics.system().AddStepListener(m_rig->constraint);
    m_state.gear = 1;
    m_state.rpm = kIdle;
    settle(0.0f);
}

Motorbike::~Motorbike()
{
    m_physics.system().RemoveStepListener(m_rig->constraint);
    m_physics.system().RemoveConstraint(m_rig->constraint);
    m_rig->constraint = nullptr;
    m_physics.removeAndDestroy(m_body);
}

void Motorbike::lift(const glm::vec3& at, float yaw)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetPositionAndRotation(m_body, toJolt(at), toJolt(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), JPH::EActivation::Activate);
    bi.SetLinearAndAngularVelocity(m_body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    for (JPH::uint k = 0; k < 2; ++k)
        m_rig->constraint->GetWheel(k)->SetAngularVelocity(0.0f);
    // Nor does it remember how hard its springs and tyres were pushing where it lay.
    m_rig->constraint->ResetWarmStart();
    m_rig->controller->SetDriverInput(0.0f, 0.0f, 0.0f, 0.0f);
    m_fallen = false;
    m_down = m_yaw = m_turn = m_due = m_trim = m_bars = m_gone = m_prop = 0.0f;
    m_state.gear = 1;
    m_state.velocity = m_before = m_turning = glm::vec3(0.0f);
    settle(0.0f);
}

void Motorbike::drive(const redline::physics::DriverInput& in, float dt, float wet)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    m_before = m_state.velocity;
    const glm::quat rot = m_state.rotation;
    const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
    const float v = m_state.forwardSpeed, total = kMass + m_tune.rider;
    const JPH::Wheel *fw = m_rig->constraint->GetWheel(0), *rw = m_rig->constraint->GetWheel(1);
    m_rig->controller->GetTransmission().Set(0, 0.0f);
    // Narrow ribbed crossplies: less than a car's at best, and a good deal less in the rain.
    const float grip = 0.98f * m_tune.grip * (1.0f - 0.26f * wet);
    for (JPH::WheelSettingsWV* w : m_rig->wheels) {
        w->mLongitudinalFriction.Clear();
        for (const auto& [x, y] : {std::pair{0.0f, 0.0f}, {0.06f, 1.1f}, {0.2f, 1.0f}, {1.0f, 0.72f}})
            w->mLongitudinalFriction.AddPoint(x, y * grip);
        w->mLateralFriction.Clear();
        // The back tyre is the fatter: it takes hold at a smaller angle and lets go after the
        // front, which is what keeps a motorcycle pointing the way it is going.
        const bool rear = w == m_rig->wheels[1];
        for (const auto& [x, y] : {std::pair{0.0f, 0.0f}, {rear ? 2.8f : 5.0f, 1.0f}, {rear ? 8.0f : 10.0f, 1.05f}, {30.0f, 0.78f}, {90.0f, 0.62f}})
            w->mLateralFriction.AddPoint(x, y * grip * (rear ? 1.06f : 1.0f));
    }
    if (m_fallen) {
        for (JPH::WheelSettingsWV* w : m_rig->wheels)
            w->mMaxBrakeTorque = 0.0f;
        m_rig->controller->SetDriverInput(0.0f, 0.0f, 0.0f, 0.0f);
        m_state.rpm += (kIdle - m_state.rpm) * std::min(1.0f, dt * 2.0f);
        m_state.throttle = 0.0f;
        return;
    }
    // Drums, twin leading shoe in front. The rider lets the lever go a little as the back
    // goes light, or as the front begins to skid.
    const bool backing = in.brake > 0.05f && in.throttle < 0.05f && v < 0.6f;
    float front = backing ? 0.0f : in.brake;
    const float rearLoad = rw->HasContact() ? std::max(rw->GetSuspensionLambda() / std::max(dt, 1e-4f), 0.0f) : 0.0f;
    const float frontSlip = std::abs(static_cast<const JPH::WheelWV*>(fw)->mLongitudinalSlip);
    if (front > 0.0f) {
        m_front = rearLoad / (total * kG) < 0.12f || frontSlip > 0.12f ? std::max(0.0f, m_front - dt * 9.0f) : std::min(1.0f, m_front + dt * 3.0f);
        front *= m_front;
    } else
        m_front = 1.0f;
    // What each tyre has left over from holding the corner: a rider who squeezes past it goes down.
    const float side = std::min(std::abs(v * m_yaw) / kG / std::max(grip, 0.1f), 1.0f), spare = std::sqrt(std::max(0.05f, 1.0f - side * side));
    const float frontLoad = fw->HasContact() ? std::max(fw->GetSuspensionLambda() / std::max(dt, 1e-4f), 0.0f) : 0.0f;
    const float rear = std::max(in.brake * (backing ? 0.0f : 0.75f), in.handbrake ? 1.0f : 0.0f);
    m_rig->wheels[0]->mMaxBrakeTorque = (in.handbrake && std::abs(v) < 1.0f ? 200.0f : 0.0f) + std::min(420.0f * front, frontLoad * grip * spare * 0.92f * kFront);
    m_rig->wheels[1]->mMaxBrakeTorque = in.handbrake ? 210.0f * rear : std::min(210.0f * rear, rearLoad * grip * spare * 0.85f * kRear);
    m_state.braking = in.brake > 0.05f || in.handbrake;
    // The bars. What is asked for is a tightness of turn, no tighter than a lean the rider would
    // care to hold in this weather and not at once; they feel for the angle that gives it, and
    // let the front wheel castor the way the bike is really going when the back steps out.
    const float comfy = std::min(kLeanMost, std::atan(0.82f * grip)), vv = std::max(std::abs(v), 1.0f);
    const float tightest = std::min(std::tan(kLock) / kWheelbase, kG * std::tan(comfy) / (vv * vv));
    const float want = std::clamp(std::tan(std::clamp(in.steer, -1.0f, 1.0f) * kLock) / kWheelbase, -tightest, tightest); // 1/m, + = to the right
    const float quick = dt * std::max(tightest * 1.9f, 0.010f);
    m_turn = std::clamp(m_turn + std::clamp(want - m_turn, -quick, quick), -tightest, tightest);
    m_due += (m_turn - m_due) * std::min(1.0f, dt * 6.0f); // a bike takes a moment to answer
    const float missing = v > 3.0f ? (m_due + m_yaw / v) * kWheelbase : 0.0f;
    m_trim = v > 3.0f ? std::clamp(m_trim + missing * dt * 2.5f, -0.12f, 0.12f) : m_trim * std::max(0.0f, 1.0f - dt * 5.0f);
    float angle = std::atan(m_turn * kWheelbase * std::cos(m_lean)) + m_trim + 0.5f * missing;
    if (const float drift = v > 3.0f ? std::atan2(glm::dot(m_state.velocity, rot * glm::vec3(1, 0, 0)), v) : 0.0f; std::abs(drift) > 0.16f)
        angle -= drift - std::copysign(0.16f, drift);
    m_bars += (std::clamp(angle / kLock, -1.0f, 1.0f) - m_bars) * std::min(1.0f, dt * 18.0f);
    m_rig->controller->SetDriverInput(0.0f, m_bars, front > 0.0f || rear > 0.0f ? 1.0f : 0.0f, 0.0f);

    // The engine, through whichever gear keeps it on the boil.
    const float wheelRpm = std::max(v, 0.0f) / (kTau * kRear) * 60.0f;
    m_shift = std::max(0.0f, m_shift - dt);
    const float now = wheelRpm * kGears[m_state.gear - 1];
    if (m_shift <= 0.0f) {
        const float up = glm::mix(5200.0f, 9000.0f, in.throttle);
        if (now > up && m_state.gear < 4) {
            ++m_state.gear;
            m_shift = 0.28f;
        } else if (m_state.gear > 1 && wheelRpm * kGears[m_state.gear - 2] < glm::mix(4200.0f, 7600.0f, in.throttle)) {
            --m_state.gear;
            m_shift = 0.24f;
        }
    }
    const float turned = wheelRpm * kGears[m_state.gear - 1];
    const bool slipping = turned < 3800.0f && in.throttle > 0.05f; // the clutch
    const float revs = slipping ? std::max(turned, glm::mix(kIdle, 4600.0f, in.throttle)) : std::max(turned, kIdle);
    const float target = m_shift > 0.12f && in.throttle > 0.1f ? revs * 0.86f : in.handbrake && std::abs(v) < 1.0f ? glm::mix(kIdle, 6400.0f, in.throttle) : revs;
    m_state.rpm += (target - m_state.rpm) * std::min(1.0f, dt * 14.0f);
    m_state.throttle = in.throttle;
    if (rw->HasContact()) {
        const float gear = kGears[m_state.gear - 1];
        float force = m_shift > 0.10f || in.handbrake ? 0.0f : in.throttle * torqueAt(revs) * m_tune.power * gear * 0.92f / kRear;
        if (in.throttle < 0.05f && !slipping && v > 1.5f) // shut off: it drags
            force = -(2.0f + turned * 0.0006f) * gear / kRear;
        if (backing)
            force = v > -1.1f ? -260.0f : 0.0f; // feet
        if (force > 0.0f) { // eased as the front comes up
            m_ease = frontLoad / (total * kG) < 0.10f ? std::max(0.25f, m_ease - dt * 6.0f) : std::min(1.0f, m_ease + dt * 2.5f);
            force *= m_ease;
        }
        // No more than the tyre has left over from holding the corner.
        const float left = rearLoad * grip * 0.97f * spare;
        force = std::clamp(force, -left, left);
        const glm::vec3 along = toGlm(rw->GetContactLongitudinal());
        bi.AddForce(m_body, toJolt((glm::dot(along, fwd) < 0.0f ? -along : along) * force), rw->GetContactPosition(), JPH::EActivation::Activate);
    }
    // Air, flat on the tank or not, and the tyres rolling.
    if (const float s = glm::length(m_state.velocity); s > 0.05f) {
        const glm::vec3 com = toGlm(JPH::Vec3(bi.GetCenterOfMassPosition(m_body)));
        bi.AddForce(m_body, toJolt(-0.5f * 1.2f * 0.42f * s * m_state.velocity - m_state.velocity / s * std::min(0.015f * total * kG, total * s * 2.0f)), toJolt(com), JPH::EActivation::DontActivate);
    }
    // Balance: at the lean where the push of the road goes through the weight, tan(lean) = v^2 k / g,
    // for the turn the rider means to make. (Leaning to the turn it happens to be making, as
    // Redline's bicycles do, sets a faster machine weaving.) Stopped, upright on a foot.
    if (rw->HasContact() || fw->HasContact()) {
        const float turn = glm::dot(m_turning, glm::vec3(0, 1, 0));
        m_yaw += (turn - m_yaw) * std::min(1.0f, dt * 12.0f);
        const float lean = std::clamp(std::atan(v * std::abs(v) * m_due / kG), -kLeanMost, kLeanMost), rolling = glm::dot(m_turning, fwd);
        bi.AddTorque(m_body, toJolt(fwd * (total * (55.0f * (lean - m_lean) - 11.0f * rolling))), JPH::EActivation::Activate);
    }
}

void Motorbike::settle(float dt)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    JPH::RVec3 p;
    JPH::Quat q;
    bi.GetPositionAndRotation(m_body, p, q);
    m_state.position = toGlm(JPH::Vec3(p));
    m_state.rotation = toGlm(q);
    m_state.velocity = toGlm(bi.GetLinearVelocity(m_body));
    m_turning = toGlm(bi.GetAngularVelocity(m_body));
    const glm::vec3 fwd = m_state.rotation * glm::vec3(0, 0, 1), left = m_state.rotation * glm::vec3(1, 0, 0);
    m_state.forwardSpeed = glm::dot(m_state.velocity, fwd);
    m_state.reversing = m_state.forwardSpeed < -0.2f;
    m_lean = std::asin(std::clamp(left.y, -1.0f, 1.0f));
    const JPH::Wheel *fw = m_rig->constraint->GetWheel(0), *rw = m_rig->constraint->GetWheel(1);
    m_steer = fw->GetSteerAngle();
    m_spin += m_state.forwardSpeed * dt / kRear;
    m_state.wheelsOnGround = int(fw->HasContact()) + int(rw->HasContact());
    float slide = 0.0f;
    for (const JPH::Wheel* w : {fw, rw}) {
        const auto* k = static_cast<const JPH::WheelWV*>(w);
        if (w->HasContact() && glm::length(m_state.velocity) > 2.5f)
            slide = std::max({slide, glm::smoothstep(0.15f, 0.5f, std::abs(k->mLongitudinalSlip)), glm::smoothstep(0.12f, 0.40f, std::abs(k->mLateralSlip))});
    }
    m_slip += (slide - m_slip) * std::min(1.0f, dt * 15.0f);
    if (dt <= 0.0f)
        return;
    if (m_fallen) {
        m_down += dt;
        // Leather and wool on wet asphalt; whatever is in the way stops them.
        const float s = glm::length(m_sliding);
        m_sliding *= s > 0.01f ? std::max(0.0f, s - 6.0f * dt) / s : 0.0f;
        const glm::vec3 up(0, 0.35f, 0), to = m_rider + m_sliding * dt;
        if (s > 0.05f) {
            if (m_physics.sphereCast(m_rider + up, to + up, 0.24f, true) < 0.99f)
                m_sliding *= -0.12f;
            else
                m_rider = to;
        }
        return;
    }
    // Off it goes: a hit no brake could give, the tyres gone for good, or over the back.
    const float sideways = glm::dot(m_state.velocity, left);
    m_gone = std::abs(sideways) > 0.42f * std::max(std::abs(m_state.forwardSpeed), 2.0f) && m_state.wheelsOnGround > 0 ? m_gone + dt : 0.0f;
    const bool hit = glm::length(m_state.velocity - m_before) > 7.0f;
    m_prop = std::abs(m_lean) > 0.62f && glm::length(m_state.velocity) < 1.0f ? m_prop + dt : 0.0f; // against a wall, say
    if (hit || m_prop > 0.5f || m_gone > 0.35f || std::abs(m_lean) > 1.15f || std::abs(std::asin(std::clamp(fwd.y, -1.0f, 1.0f))) > 1.1f) {
        m_fallen = true;
        m_why = hit ? "a hit" : m_gone > 0.35f ? "the tyres" : "tipped over";
        m_down = 0.0f;
        m_thrown = hit ? glm::mix(m_before, m_state.velocity, 0.5f) : m_state.velocity;
        m_rider = {m_state.position.x, m_state.position.y, m_state.position.z};
        m_sliding = {m_thrown.x, 0.0f, m_thrown.z};
        // Nothing holds it up now: over to the side it was leaning.
        const float side = m_lean < 0.0f ? -1.0f : 1.0f;
        bi.SetAngularVelocity(m_body, toJolt(m_turning + fwd * (side * 2.2f)));
    }
}

} // namespace deck::tokyo
