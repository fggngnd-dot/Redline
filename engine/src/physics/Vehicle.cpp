#include "redline/physics/Vehicle.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace redline::physics {

std::vector<glm::vec2> VehicleSettings::defaultLongitudinalGrip()
{
    // Peaks at a little slip (about 8%), then falls off; locked up: a little less grip (the tyres squeal).
    return {{0.0f, 0.0f}, {0.08f, 1.15f}, {0.25f, 1.05f}, {1.0f, 0.95f}};
}

std::vector<glm::vec2> VehicleSettings::defaultLateralGrip()
{
    return {{0.0f, 0.0f}, {5.0f, 1.12f}, {12.0f, 1.0f}, {30.0f, 0.82f}, {90.0f, 0.75f}};
}

namespace {
// A curve from the settings (or the default tyre); returns its highest grip.
float setCurve(JPH::LinearCurve& curve, const std::vector<glm::vec2>& points, const std::vector<glm::vec2>& fallback)
{
    const std::vector<glm::vec2>& p = points.size() >= 2 ? points : fallback;
    curve.Clear();
    float peak = 0.0f;
    for (const glm::vec2& q : p) {
        curve.AddPoint(q.x, q.y);
        peak = std::max(peak, q.y);
    }
    return peak;
}

constexpr float kPi = 3.14159265f;
constexpr float kAirDensity = 1.225f; // kg/m³

// The body's collision shape: a convex hull around the outline, with the
// centre of mass moved down and forward to where the heavy parts are.
JPH::RefConst<JPH::Shape> makeBodyShape(const VehicleSettings& s)
{
    JPH::RefConst<JPH::Shape> hull;
    if (s.hullPoints.size() >= 4) {
        JPH::Array<JPH::Vec3> pts;
        pts.reserve(s.hullPoints.size());
        for (const glm::vec3& p : s.hullPoints)
            pts.push_back(toJolt(p));
        JPH::ConvexHullShapeSettings hs(pts, 0.03f);
        auto r = hs.Create();
        if (r.IsValid())
            hull = r.Get();
    }
    if (!hull) {
        const float halfLen = s.wheelbase * 0.5f + s.wheelRadius * 2.0f;
        hull = JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0, 0.85f, s.axleCenter), JPH::Quat::sIdentity(),
                                                   new JPH::BoxShape(JPH::Vec3(0.88f, 0.55f, halfLen)))
                   .Create()
                   .Get();
    }
    const JPH::Vec3 wanted(0.0f, s.centerOfMassHeight, s.axleCenter + s.centerOfMassForward);
    return JPH::OffsetCenterOfMassShapeSettings(wanted - hull->GetCenterOfMass(), hull).Create().Get();
}

} // namespace

Vehicle::Vehicle(PhysicsWorld& world, const VehicleSettings& settings, const glm::vec3& position,
                 const glm::quat& rotation)
    : m_world(world), m_settings(settings)
{
    const VehicleSettings& s = m_settings;
    JPH::BodyCreationSettings bs(makeBodyShape(s), toJolt(position), toJolt(rotation), JPH::EMotionType::Dynamic,
                                 Layers::Moving);
    bs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    bs.mMassPropertiesOverride.mMass = s.mass;
    bs.mFriction = 0.45f;     // metal scraping along a wall
    bs.mRestitution = 0.12f;  // crumple, don't bounce
    bs.mLinearDamping = 0.0f; // air drag is added by hand (it grows with speed squared)
    bs.mAngularDamping = 0.15f;
    bs.mMotionQuality = JPH::EMotionQuality::LinearCast; // no tunnelling through walls at 200 km/h
    bs.mUserData = uint64_t(s.mass * 1000.0f);           // grams: characters feel how heavy a hit was
    m_body = m_world.bodies().CreateAndAddBody(bs, JPH::EActivation::Activate); // settles onto its springs, then sleeps

    // --- Wheels ---
    JPH::VehicleConstraintSettings vc;
    vc.mUp = JPH::Vec3::sAxisY();
    vc.mForward = JPH::Vec3::sAxisZ();
    vc.mMaxPitchRollAngle = std::clamp(s.maxPitchRollDegrees, 5.0f, 180.0f) * kPi / 180.0f; // 180: cars can roll over
    const float minLength = 0.06f;
    const float maxLength = minLength + s.suspensionTravel;
    for (int i = 0; i < 4; ++i) {
        const bool front = i < 2, left = (i % 2) == 0;
        const float hz = front ? s.frontSpringHz : s.rearSpringHz;
        // How far the spring sinks under the car's weight, so the wheel
        // sits at the right height (centre at y = radius) when parked.
        const float sag = 9.81f / ((2.0f * kPi * hz) * (2.0f * kPi * hz));
        const float restLength = std::clamp(maxLength - sag, minLength + 0.02f, maxLength - 0.01f);
        const float track = front ? s.frontTrack : s.rearTrack;
        JPH::Ref<JPH::WheelSettingsWV> w = new JPH::WheelSettingsWV;
        w->mPosition = JPH::Vec3((left ? 0.5f : -0.5f) * track, s.wheelRadius + restLength,
                                 s.axleCenter + (front ? 0.5f : -0.5f) * s.wheelbase);
        w->mSuspensionDirection = JPH::Vec3(0, -1, 0);
        w->mSteeringAxis = JPH::Vec3(0, 1, 0);
        w->mWheelUp = JPH::Vec3(0, 1, 0);
        w->mWheelForward = JPH::Vec3(0, 0, 1);
        w->mSuspensionMinLength = minLength;
        w->mSuspensionMaxLength = maxLength;
        w->mSuspensionSpring.mFrequency = hz;
        w->mSuspensionSpring.mDamping = s.damping;
        w->mRadius = s.wheelRadius;
        w->mWidth = s.wheelWidth;
        w->mMaxSteerAngle = front ? s.maxSteerDegrees * kPi / 180.0f : 0.0f;
        w->mMaxBrakeTorque = s.brakeTorque * (front ? 1.2f : 0.8f); // more braking up front, like real cars
        w->mMaxHandBrakeTorque = front ? 0.0f : s.handbrakeTorque;
        w->mInertia = 0.5f * 20.0f * s.wheelRadius * s.wheelRadius; // a ~20 kg wheel and tyre
        m_wheelSettings[size_t(i)] = w.GetPtr();
        m_wheelRest[size_t(i)] = toGlm(w->mPosition);
        w->mAngularDamping = 0.25f; // rolling resistance
        // Tyre grip: peaks at a little slip, then falls off as it slides.
        m_peakLongitudinal = setCurve(w->mLongitudinalFriction, s.longitudinalGrip, VehicleSettings::defaultLongitudinalGrip());
        setCurve(w->mLateralFriction, s.lateralGrip, VehicleSettings::defaultLateralGrip());
        vc.mWheels.push_back(JPH::Ref<JPH::WheelSettings>(w.GetPtr()));
    }
    vc.mAntiRollBars.resize(2);
    vc.mAntiRollBars[0].mLeftWheel = 0;
    vc.mAntiRollBars[0].mRightWheel = 1;
    vc.mAntiRollBars[0].mStiffness = s.antiRollStiffness;
    vc.mAntiRollBars[1].mLeftWheel = 2;
    vc.mAntiRollBars[1].mRightWheel = 3;
    vc.mAntiRollBars[1].mStiffness = s.antiRollStiffness * 0.8f;

    // --- Engine, gearbox, differentials ---
    JPH::Ref<JPH::WheeledVehicleControllerSettings> cs = new JPH::WheeledVehicleControllerSettings;
    cs->mEngine.mMaxTorque = s.engineTorque;
    cs->mEngine.mMinRPM = s.idleRpm;
    cs->mEngine.mMaxRPM = s.redlineRpm;
    cs->mEngine.mInertia = 0.25f;
    cs->mEngine.mAngularDamping = 0.15f;
    cs->mEngine.mNormalizedTorque.Clear(); // a typical petrol engine: weak at idle, peak in the middle, fading at the top
    cs->mEngine.mNormalizedTorque.AddPoint(0.0f, 0.65f);
    cs->mEngine.mNormalizedTorque.AddPoint(0.35f, 0.92f);
    cs->mEngine.mNormalizedTorque.AddPoint(0.6f, 1.0f);
    cs->mEngine.mNormalizedTorque.AddPoint(0.85f, 0.94f);
    cs->mEngine.mNormalizedTorque.AddPoint(1.0f, 0.78f);
    cs->mTransmission.mMode = JPH::ETransmissionMode::Auto;
    cs->mTransmission.mGearRatios.clear();
    for (float g : s.gearRatios)
        cs->mTransmission.mGearRatios.push_back(g);
    cs->mTransmission.mReverseGearRatios = {s.reverseRatio};
    cs->mTransmission.mShiftUpRPM = s.shiftUpRpm;
    cs->mTransmission.mShiftDownRPM = s.shiftDownRpm;
    cs->mTransmission.mSwitchTime = s.shiftTime;
    cs->mTransmission.mClutchReleaseTime = 0.25f;
    cs->mTransmission.mSwitchLatency = 0.4f;
    cs->mTransmission.mClutchStrength = 12.0f;
    auto axle = [&](int l, int r, float share) {
        JPH::VehicleDifferentialSettings d;
        d.mLeftWheel = l;
        d.mRightWheel = r;
        d.mDifferentialRatio = s.finalDrive;
        d.mLimitedSlipRatio = 1.4f;
        d.mEngineTorqueRatio = share;
        cs->mDifferentials.push_back(d);
    };
    switch (s.drive) {
    case DriveLayout::FrontWheel: axle(0, 1, 1.0f); break;
    case DriveLayout::RearWheel: axle(2, 3, 1.0f); break;
    case DriveLayout::AllWheel:
        axle(0, 1, 0.4f);
        axle(2, 3, 0.6f);
        break;
    }
    cs->mDifferentialLimitedSlipRatio = 1.4f;
    vc.mController = cs;

    JPH::BodyLockWrite lock(m_world.system().GetBodyLockInterface(), m_body);
    m_constraint = new JPH::VehicleConstraint(lock.GetBody(), vc);
    m_controller = static_cast<JPH::WheeledVehicleController*>(m_constraint->GetController());
    // Tyre grip per axle, and a handbrake that lets the rear step out (for drifts and handbrake turns).
    m_controller->SetTireMaxImpulseCallback([this](JPH::uint wheel, float& outLong, float& outLat, float suspension,
                                                   float longFriction, float latFriction, float, float, float) {
        const bool front = wheel < 2;
        float grip = front ? m_settings.frontGrip : m_settings.rearGrip;
        float lateral = 1.0f;
        if (!front && m_controller->GetHandBrakeInput() > 0.0f)
            lateral = 0.55f;
        // Anti-lock brakes: under the foot brake the tyre is held near its
        // peak slip instead of skidding, so it keeps its best grip (Jolt
        // solves at 60 Hz, far too coarse to pulse the brakes for real).
        if (m_controller->GetBrakeInput() > 0.0f && m_controller->GetHandBrakeInput() == 0.0f)
            longFriction = std::max(longFriction, m_peakLongitudinal);
        if (m_flat[wheel])
            grip *= 0.42f; // a flat tyre: rim on rubber
        if (m_detached[wheel])
            grip = 0.0f;   // nothing there: the hub drags on the road
        outLong = longFriction * suspension * grip;
        outLat = latFriction * suspension * grip * lateral;
    });
    // Grip comes from the tyre curves above, not from the friction of what
    // the wheel stands on (Jolt would otherwise blend in the road's friction).
    m_baseTorque = s.engineTorque;
    for (const JPH::VehicleDifferentialSettings& d : m_controller->GetDifferentials())
        m_baseDifferentials.push_back(d);
    m_constraint->SetCombineFriction([](JPH::uint, float&, float&, const JPH::Body&, const JPH::SubShapeID&) {});
    m_tester = new JPH::VehicleCollisionTesterCastCylinder(Layers::Moving, 0.05f);
    m_constraint->SetVehicleCollisionTester(m_tester);
    m_world.system().AddConstraint(m_constraint);
    m_world.system().AddStepListener(m_constraint);
    lock.ReleaseLock();
    park();
    afterPhysics();
}

Vehicle::~Vehicle()
{
    m_world.system().RemoveStepListener(m_constraint);
    m_world.system().RemoveConstraint(m_constraint);
    m_constraint = nullptr;
    m_world.removeAndDestroy(m_body);
}

void Vehicle::puncture(int wheel)
{
    if (wheel < 0 || wheel >= 4 || m_flat[size_t(wheel)] || !m_wheelSettings[size_t(wheel)])
        return;
    m_flat[size_t(wheel)] = true;
    // The tyre's sidewall folds: the rim drops most of the way to the road.
    JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(wheel)];
    w.mRadius = std::max(w.mRadius - std::min(0.09f, w.mRadius * 0.3f), 0.12f);
    JPH::BodyInterface& bi = m_world.bodies();
    bi.ActivateBody(m_body);
}

void Vehicle::setHull(const std::vector<glm::vec3>& points)
{
    if (points.size() < 4)
        return;
    VehicleSettings s = m_settings;
    s.hullPoints = points;
    JPH::RefConst<JPH::Shape> shape = makeBodyShape(s);
    if (!shape)
        return;
    m_world.bodies().SetShape(m_body, shape, false, JPH::EActivation::Activate);
}

void Vehicle::retune(const VehicleSettings& in)
{
    VehicleSettings s = in;
    // What can't change on a live car keeps its old value.
    s.mass = m_settings.mass;
    s.hullPoints = m_settings.hullPoints;
    s.centerOfMassHeight = m_settings.centerOfMassHeight;
    s.centerOfMassForward = m_settings.centerOfMassForward;
    s.wheelbase = m_settings.wheelbase;
    s.axleCenter = m_settings.axleCenter;
    s.frontTrack = m_settings.frontTrack;
    s.rearTrack = m_settings.rearTrack;
    s.wheelRadius = m_settings.wheelRadius;
    s.wheelWidth = m_settings.wheelWidth;
    s.suspensionTravel = m_settings.suspensionTravel;
    s.rideHeight = m_settings.rideHeight;
    s.drive = m_settings.drive;
    if (s.gearRatios.empty())
        s.gearRatios = m_settings.gearRatios;
    m_settings = s;

    JPH::VehicleEngine& e = m_controller->GetEngine();
    m_baseTorque = s.engineTorque;
    e.mMaxTorque = m_baseTorque * m_enginePower;
    e.mMinRPM = s.idleRpm;
    e.mMaxRPM = std::max(s.redlineRpm, s.idleRpm + 500.0f);
    JPH::VehicleTransmission& t = m_controller->GetTransmission();
    t.mGearRatios.clear();
    for (float g : s.gearRatios)
        t.mGearRatios.push_back(g);
    if (t.GetCurrentGear() > int(t.mGearRatios.size()))
        t.Set(int(t.mGearRatios.size()), 1.0f);
    t.mReverseGearRatios = {s.reverseRatio};
    t.mShiftUpRPM = s.shiftUpRpm;
    t.mShiftDownRPM = s.shiftDownRpm;
    t.mSwitchTime = s.shiftTime;
    for (JPH::VehicleDifferentialSettings& d : m_controller->GetDifferentials())
        d.mDifferentialRatio = s.finalDrive;
    JPH::VehicleAntiRollBars& bars = m_constraint->GetAntiRollBars();
    if (bars.size() >= 2) {
        bars[0].mStiffness = s.antiRollStiffness;
        bars[1].mStiffness = s.antiRollStiffness * 0.8f;
    }
    for (int i = 0; i < 4; ++i) {
        JPH::WheelSettingsWV* w = m_wheelSettings[size_t(i)];
        if (!w)
            continue;
        const bool front = i < 2;
        w->mSuspensionSpring.mFrequency = front ? s.frontSpringHz : s.rearSpringHz;
        w->mSuspensionSpring.mDamping = s.damping;
        w->mMaxSteerAngle = front ? s.maxSteerDegrees * kPi / 180.0f : 0.0f;
        if (!m_detached[size_t(i)]) {
            w->mMaxBrakeTorque = s.brakeTorque * (front ? 1.2f : 0.8f);
            w->mMaxHandBrakeTorque = front ? 0.0f : s.handbrakeTorque;
        }
        m_peakLongitudinal = setCurve(w->mLongitudinalFriction, s.longitudinalGrip, VehicleSettings::defaultLongitudinalGrip());
        setCurve(w->mLateralFriction, s.lateralGrip, VehicleSettings::defaultLateralGrip());
    }
    applyDrivetrain();
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::setDrivetrainDamage(const DrivetrainDamage& damage)
{
    if (damage == m_drivetrain)
        return;
    m_drivetrain = damage;
    applyDrivetrain();
    m_world.bodies().ActivateBody(m_body);
}

bool Vehicle::driveLost() const
{
    if (m_drivetrain.clutch <= 0.02f)
        return true;
    for (const JPH::VehicleDifferentialSettings& d : m_baseDifferentials) {
        const int axle = d.mLeftWheel < 2 ? 0 : 1;
        if (!m_drivetrain.axleBroken[size_t(axle)])
            return false;
    }
    return true;
}

// Puts the crash damage on top of the handling numbers (m_settings).
void Vehicle::applyDrivetrain()
{
    const DrivetrainDamage& d = m_drivetrain;
    JPH::VehicleTransmission& t = m_controller->GetTransmission();
    // Stripped gears: the box only finds the low ones.
    const int gears = int(m_settings.gearRatios.size());
    const int top = d.topGear > 0 ? std::min(d.topGear, gears) : gears;
    t.mGearRatios.clear();
    for (int i = 0; i < top; ++i)
        t.mGearRatios.push_back(m_settings.gearRatios[size_t(i)]);
    if (t.GetCurrentGear() > top)
        t.Set(top, t.GetClutchFriction());
    // A cooked clutch slips: the engine flares, the car barely pulls.
    const bool noDrive = driveLost();
    t.mClutchStrength = noDrive ? 0.001f : 12.0f * std::clamp(d.clutch, 0.05f, 1.0f);
    // Broken shafts: only the axles still joined to the gearbox are driven
    // (their shares of the torque scaled back up to the whole of it).
    auto& diffs = m_controller->GetDifferentials();
    diffs.clear();
    float share = 0.0f;
    for (const JPH::VehicleDifferentialSettings& base : m_baseDifferentials)
        if (!d.axleBroken[base.mLeftWheel < 2 ? 0 : 1]) {
            diffs.push_back(base);
            share += base.mEngineTorqueRatio;
        }
    if (diffs.empty())
        diffs.push_back(m_baseDifferentials.front()); // nothing joined: the clutch above is open, the engine just revs
    else
        for (JPH::VehicleDifferentialSettings& df : diffs) {
            df.mDifferentialRatio = m_settings.finalDrive;
            df.mEngineTorqueRatio /= std::max(share, 1e-3f);
        }
    if (diffs.size() == 1)
        diffs.front().mEngineTorqueRatio = 1.0f;
    // A bent rack: less lock either way.
    for (int i = 0; i < 2; ++i)
        if (JPH::WheelSettingsWV* w = m_wheelSettings[size_t(i)])
            w->mMaxSteerAngle = m_settings.maxSteerDegrees * kPi / 180.0f * std::clamp(d.steering, 0.2f, 1.0f);
}

void Vehicle::setEnginePower(float fraction)
{
    m_enginePower = std::clamp(fraction, 0.0f, 1.0f);
    m_controller->GetEngine().mMaxTorque = m_baseTorque * m_enginePower;
}

void Vehicle::setWheelAlignment(int wheel, const glm::vec3& offset, const glm::quat& tilt)
{
    if (wheel < 0 || wheel >= 4 || !m_wheelSettings[size_t(wheel)])
        return;
    JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(wheel)];
    w.mPosition = toJolt(m_wheelRest[size_t(wheel)] + offset);
    w.mWheelForward = toJolt(glm::normalize(tilt * glm::vec3(0, 0, 1)));
    w.mWheelUp = toJolt(glm::normalize(tilt * glm::vec3(0, 1, 0)));
    w.mSteeringAxis = w.mWheelUp;
    m_wheelTilt[size_t(wheel)] = tilt;
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::detachWheel(int wheel)
{
    if (wheel < 0 || wheel >= 4 || m_detached[size_t(wheel)] || !m_wheelSettings[size_t(wheel)])
        return;
    m_detached[size_t(wheel)] = true;
    // The hub's stub (a few cm of brake disc) is all that's left to stand on.
    JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(wheel)];
    w.mRadius = std::max(0.1f, w.mRadius * 0.45f);
    w.mMaxBrakeTorque = 0.0f;
    w.mMaxHandBrakeTorque = 0.0f;
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::teleport(const glm::vec3& position, const glm::quat& rotation)
{
    JPH::BodyInterface& bi = m_world.bodies();
    bi.SetPositionAndRotation(m_body, toJolt(position), toJolt(rotation), JPH::EActivation::Activate);
    bi.SetLinearAndAngularVelocity(m_body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    afterPhysics();
}

void Vehicle::park()
{
    m_parked = true;
    m_steer = 0.0f;
    m_controller->SetDriverInput(0.0f, 0.0f, 0.0f, 1.0f);
}

void Vehicle::drive(const DriverInput& in, float dt)
{
    m_parked = false;
    JPH::BodyInterface& bi = m_world.bodies();
    const float speed = m_state.forwardSpeed;

    // Keys are all-or-nothing, but a driver eases the wheel: turn in over
    // about a fifth of a second and centre a little quicker. Less lock at
    // speed, so a tap doesn't spin the car on the motorway.
    const float speedFactor = 1.0f / (1.0f + std::abs(speed) / 28.0f);
    const float target = std::clamp(in.steer, -1.0f, 1.0f) * speedFactor;
    const float rate = (std::abs(target) < std::abs(m_steer) || target * m_steer < 0.0f) ? 7.0f : 4.5f;
    m_steer += std::clamp(target - m_steer, -rate * dt, rate * dt);

    // One pedal for "go" and one for "stop": the brake key reverses once
    // the car has stopped, like most driving games.
    float forward = 0.0f, brake = 0.0f;
    if (in.throttle > 0.0f && in.brake > 0.0f) {
        forward = in.throttle; // both held: burnout (brake holds the front wheels)
        brake = 0.0f;
    } else if (in.throttle > 0.0f) {
        if (speed < -0.8f) brake = in.throttle; else { forward = in.throttle; m_direction = 1.0f; }
    } else if (in.brake > 0.0f) {
        if (speed > 0.8f && m_direction > 0.0f) brake = in.brake;
        else { forward = -in.brake; m_direction = -1.0f; }
    }
    if (forward > 0.0f && m_direction < 0.0f && speed > -0.8f)
        m_direction = 1.0f;
    float handbrake = in.handbrake ? 1.0f : 0.0f;
    if (handbrake > 0.0f && forward > 0.0f)
        forward *= 0.4f; // clutch in a bit while yanking the handbrake
    // Nobody touching anything when almost stopped: hold the car (no creeping).
    if (forward == 0.0f && brake == 0.0f && std::abs(speed) < 0.5f)
        brake = 0.3f;
    m_controller->SetDriverInput(forward, m_steer, brake, handbrake);
    m_state.throttle = std::abs(forward);
    m_state.braking = brake > 0.0f && std::abs(speed) > 0.5f;
    if (forward != 0.0f || std::abs(in.steer) > 0.0f || brake > 0.0f || handbrake > 0.0f)
        bi.ActivateBody(m_body);

    // Air drag: grows with the square of speed, which is what sets top speed.
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(m_body));
    const float vv = glm::length(v);
    if (vv > 1.0f) {
        const glm::vec3 drag = -v * (0.5f * kAirDensity * m_settings.dragCoefficient * m_settings.frontalArea * vv);
        bi.AddForce(m_body, toJolt(drag));
    }
}

void Vehicle::afterPhysics()
{
    JPH::BodyInterface& bi = m_world.bodies();
    JPH::RVec3 pos;
    JPH::Quat rot;
    bi.GetPositionAndRotation(m_body, pos, rot);
    m_state.position = toGlm(pos);
    m_state.rotation = toGlm(rot);
    m_state.velocity = toGlm(bi.GetLinearVelocity(m_body));
    const glm::vec3 fwd = m_state.rotation * glm::vec3(0, 0, 1);
    m_state.forwardSpeed = glm::dot(m_state.velocity, fwd);
    m_state.rpm = m_controller->GetEngine().GetCurrentRPM();
    m_state.gear = m_controller->GetTransmission().GetCurrentGear();
    m_state.reversing = m_state.gear < 0;
    if (m_parked) {
        m_state.throttle = 0.0f;
        m_state.braking = false;
    }

    m_state.wheelsOnGround = 0;
    const glm::quat body = m_state.rotation;
    for (int i = 0; i < 4; ++i) {
        const JPH::Wheel* w = m_constraint->GetWheel(JPH::uint(i));
        const auto* wv = static_cast<const JPH::WheelWV*>(w);
        WheelState& ws = m_wheels[size_t(i)];
        const JPH::RMat44 t = m_constraint->GetWheelWorldTransform(JPH::uint(i), JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
        ws.position = toGlm(JPH::Vec3(t.GetTranslation()));
        ws.steerAngle = w->GetSteerAngle();
        ws.steering = body * m_wheelTilt[size_t(i)] * glm::angleAxis(ws.steerAngle, glm::vec3(0, 1, 0));
        ws.detached = m_detached[size_t(i)];
        ws.spinAngle = w->GetRotationAngle();
        const JPH::WheelSettings* st = w->GetSettings();
        ws.suspension = (w->GetSuspensionLength() - st->mSuspensionMinLength) /
                        std::max(st->mSuspensionMaxLength - st->mSuspensionMinLength, 1e-3f);
        ws.onGround = w->HasContact();
        ws.longitudinalSlip = ws.onGround ? wv->mLongitudinalSlip : 0.0f;
        ws.lateralSlip = ws.onGround ? wv->mLateralSlip : 0.0f;
        if (ws.onGround) {
            ws.contactPoint = toGlm(JPH::Vec3(w->GetContactPosition()));
            ++m_state.wheelsOnGround;
        }
    }
}

} // namespace redline::physics
