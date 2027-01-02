#include "redline/physics/Vehicle.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace redline::physics {

std::vector<glm::vec2> VehicleSettings::magicFormula(float B, float C, float D, float E, float xMax, int samples)
{
    std::vector<glm::vec2> out;
    samples = std::max(samples, 4);
    for (int i = 0; i <= samples; ++i) {
        const float t = float(i) / float(samples);
        const float x = xMax * std::pow(t, 1.8f); // most points over the rise and the peak
        const float bx = B * x;
        out.emplace_back(x, D * std::sin(C * std::atan(bx - E * (bx - std::atan(bx)))));
    }
    return out;
}

std::vector<glm::vec2> VehicleSettings::defaultLongitudinalGrip()
{
    // A street tyre (fitted to the old hand-made curve): peaks near 10% slip at 1.17, a locked
    // wheel slides at 0.96 (the tyres squeal).
    return magicFormula(13.67f, 1.417f, 1.168f, -1.55f, 1.0f);
}

std::vector<glm::vec2> VehicleSettings::defaultLateralGrip()
{
    // Peaks near 6 degrees at 1.14, falls to 0.75 sliding sideways.
    return magicFormula(0.1919f, 1.569f, 1.138f, -1.402f, 90.0f);
}

namespace {

// The wheels' road finder (a cylinder or sphere cast, as below), with one change for a tyre that
// meets the corner of a step (a kerb's edge, head on). The cast reports that corner with a normal
// leaning back toward the car, wherever the cylinder's rim happens to touch it. Jolt pushes the
// suspension (and its rigid bump stop) along that normal and runs the tread's grip along the
// slope it makes, so at speed the tyre drives the car up the corner like a ski jump: a 18 cm
// kerb at 180 km/h threw cars metres into the air (vvslov's playtest, 12-24). A real tyre
// squashes over the corner and the wheel climbs on its spring. So on a corner (the cast's normal
// far from the face it touched: a ramp's own face agrees with it, and is left alone):
//  - the push is along the face the tyre stands on (the kerb's top), or straight up the
//    suspension when that face is the kerb's side;
//  - the climb reaches the spring no faster than kClimb (the wheel's own mass and the tyre take
//    the rest for the hundredths of a second it lasts) and past the bump stop the sidewall gives
//    first; landings and dips are left alone, as the body coming down onto the road explains them;
//  - the corner's normal is kept for Vehicle::updateTyres (the jolt on the tyre, and its damage).
class StepAwareTester final : public JPH::VehicleCollisionTester {
public:
    // `squash`: how far each tyre's sidewall gives before the rim meets the corner (m).
    StepAwareTester(JPH::Ref<JPH::VehicleCollisionTester> inner, std::array<glm::vec3, kMaxWheels>& edges, const std::array<float, kMaxWheels>& squash, const float& dt)
        : JPH::VehicleCollisionTester(inner->GetObjectLayer()), m_inner(std::move(inner)), m_edges(edges), m_squash(squash), m_dt(dt) {}
    bool Collide(JPH::PhysicsSystem& system, const JPH::VehicleConstraint& vc, JPH::uint wheel, JPH::RVec3Arg origin, JPH::Vec3Arg direction,
                 const JPH::BodyID& self, JPH::Body*& body, JPH::SubShapeID& sub, JPH::RVec3& position, JPH::Vec3& normal, float& length) const override
    {
        bool hit = m_inner->Collide(system, vc, wheel, origin, direction, self, body, sub, position, normal, length);
        // The city's kerbs are shells (a face and a top, nothing inside). Fast, a tyre passes the
        // face between two steps and its cast starts under the top, which it can't see from
        // below: the car would drop into the kerb. So look again from a little higher: a top that
        // the wheel has got under is a step it has run onto.
        bool under = false;
        const JPH::Vec3 v = vc.GetVehicleBody()->GetPointVelocity(origin);
        if (wheel < JPH::uint(kMaxWheels) && (m_behind[wheel] || (v - v.Dot(direction.Normalized()) * direction.Normalized()).LengthSq() > kSlow * kSlow)) {
            JPH::Body* b2 = nullptr;
            JPH::SubShapeID s2;
            JPH::RVec3 p2;
            JPH::Vec3 n2;
            float l2 = 0.0f;
            const JPH::Vec3 d = direction.Normalized();
            if (m_inner->Collide(system, vc, wheel, origin - kLookUp * d, direction, self, b2, s2, p2, n2, l2) &&
                (!hit || l2 - kLookUp < length - 0.02f) && n2.Dot(-d) > kCorner) {
                hit = under = true;
                body = b2;
                sub = s2;
                position = p2;
                normal = n2;
                length = std::max(0.0f, l2 - kLookUp);
            }
        }
        if (!hit) {
            if (wheel < JPH::uint(kMaxWheels))
                m_had[wheel] = m_behind[wheel] = false;
            return false;
        }
        if (under)
            m_behind[wheel] = true;
        if (wheel < JPH::uint(kMaxWheels))
            onStep(vc, wheel, origin, direction, *body, sub, position, normal, length);
        return true;
    }
    void PredictContactProperties(JPH::PhysicsSystem& system, const JPH::VehicleConstraint& vc, JPH::uint wheel, JPH::RVec3Arg origin,
                                  JPH::Vec3Arg direction, const JPH::BodyID& self, JPH::Body*& body, JPH::SubShapeID& sub,
                                  JPH::RVec3& position, JPH::Vec3& normal, float& length) const override
    {
        m_inner->PredictContactProperties(system, vc, wheel, origin, direction, self, body, sub, position, normal, length);
    }

private:
    static constexpr float kCorner = 0.9903f; // cos 8 degrees: the cast's normal that far from the face is a corner
    static constexpr float kStep = 0.05f;     // m: the road coming up this much in one step, unexplained, is a step
    static constexpr float kLookUp = 0.3f;    // m: how far above its usual start a wheel looks for a step it has run under
    static constexpr float kClimb = 2.5f;     // m/s: how fast a step can shove a wheel up into its arch
    static constexpr float kSlow = 6.0f;      // m/s (about 22 km/h): slower than this a step is left to Jolt
    void onStep(const JPH::VehicleConstraint& vc, JPH::uint wheel, JPH::RVec3Arg origin, JPH::Vec3Arg direction, const JPH::Body& body,
                const JPH::SubShapeID& sub, JPH::RVec3Arg position, JPH::Vec3& normal, float& length) const
    {
        const JPH::Vec3 up = -direction.Normalized();
        const JPH::Vec3 face = body.GetWorldSpaceSurfaceNormal(sub, position);
        const float stop = vc.GetWheel(wheel)->GetSettings()->mSuspensionMinLength;
        const float dt = std::clamp(m_dt, 1e-4f, 0.1f);
        const float descend = std::max(0.0f, vc.GetVehicleBody()->GetPointVelocity(origin).Dot(-up));
        const bool level = face.Dot(up) > kCorner;
        JPH::Vec3 along = vc.GetVehicleBody()->GetPointVelocity(origin);
        along -= along.Dot(up) * up;
        // Slow, a tyre rolls up a kerb or a parking bump on its own: Jolt's contact is right then.
        const bool fast = along.LengthSq() > kSlow * kSlow;
        if (!fast && !m_behind[wheel]) {
            m_last[wheel] = length;
            m_had[wheel] = true;
            return;
        }
        if (normal.Dot(face) < kCorner && normal.Dot(up) < kCorner) {
            m_edges[wheel] = toGlm(normal); // on the corner
            normal = level ? face : up;
            m_behind[wheel] = true;
        } else if (m_had[wheel] && level && m_last[wheel] - length - descend * dt > kStep) {
            m_behind[wheel] = true; // already on the top of it: the road came up all at once
            if (along.LengthSq() > 1.0f)
                m_edges[wheel] = toGlm((up - along.Normalized()).Normalized()); // (a corner facing the way it came from)
        }
        if (m_behind[wheel]) {
            const float road = length; // where the road really is
            if (length < stop)
                length = std::min(stop, length + m_squash[wheel]);
            const float most = m_had[wheel] ? m_last[wheel] - (descend + kClimb) * dt : length;
            // (Never shoved past the bump stop either: Jolt's stop is rigid.)
            length = std::max(length, std::max(most, stop));
            if (road >= most && road >= stop)
                m_behind[wheel] = false; // caught up with the road
        }
        m_last[wheel] = length;
        m_had[wheel] = true;
    }
    JPH::Ref<JPH::VehicleCollisionTester> m_inner;
    std::array<glm::vec3, kMaxWheels>& m_edges;
    const std::array<float, kMaxWheels>& m_squash;
    const float& m_dt; // the vehicle's last step
    mutable std::array<float, kMaxWheels> m_last{}; // the suspension length each wheel was given last step
    mutable std::array<bool, kMaxWheels> m_had{};   // it had a contact last step
    mutable std::array<bool, kMaxWheels> m_behind{}; // climbing a step's corner, still below the road
};
// A curve from the settings (or the default tyre); returns its highest grip (and where it is).
float setCurve(JPH::LinearCurve& curve, const std::vector<glm::vec2>& points, const std::vector<glm::vec2>& fallback,
               float* peakAt = nullptr)
{
    const std::vector<glm::vec2>& p = points.size() >= 2 ? points : fallback;
    curve.Clear();
    float peak = 0.0f;
    for (const glm::vec2& q : p) {
        curve.AddPoint(q.x, q.y);
        if (q.y > peak && peakAt)
            *peakAt = q.x;
        peak = std::max(peak, q.y);
    }
    return peak;
}

constexpr float kPi = 3.14159265f;
constexpr float kAirDensity = 1.225f; // kg/m³

// A wheel's steering lock (radians; Jolt turns every wheel by its own lock times the input): the front pair's, or
// on a rear-steered machine the back pair's, turned the other way so the same input turns the same way.
float steerLimit(const VehicleSettings& s, bool front)
{
    if ((s.trailer && !(s.dolly && front)) || front == s.rearSteer || s.tracked)
        return 0.0f;
    return s.maxSteerDegrees * kPi / 180.0f * (front ? 1.0f : -1.0f);
}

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
    if (!s.extraBoxes.empty()) {
        JPH::StaticCompoundShapeSettings compound;
        compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), hull);
        for (const auto& [centre, half] : s.extraBoxes)
            compound.AddShape(toJolt(centre), JPH::Quat::sIdentity(),
                              new JPH::BoxShape(toJolt(glm::max(half, glm::vec3(0.06f))), 0.05f));
        auto r = compound.Create();
        if (r.IsValid())
            hull = r.Get();
    }
    const JPH::Vec3 wanted(0.0f, s.centerOfMassHeight, s.axleCenter + s.centerOfMassForward);
    return JPH::OffsetCenterOfMassShapeSettings(wanted - hull->GetCenterOfMass(), hull).Create().Get();
}

// The lowest point of the body in its own frame (PhysicsWorld::setSoftUnderside).
float floorOf(const VehicleSettings& s)
{
    float y = 1e9f;
    for (const glm::vec3& p : s.hullPoints)
        y = std::min(y, p.y);
    if (s.hullPoints.size() < 4)
        y = 0.30f; // the stand-in box (makeBodyShape)
    for (const auto& [centre, half] : s.extraBoxes)
        y = std::min(y, centre.y - std::max(half.y, 0.06f));
    return y;
}

// The suspension spring: rated by frequency against the body's own weight, or, when the wheel's
// load is known (a trailer's tandem carries only part of its weight), a plain spring and damper for that.
void setSpring(JPH::WheelSettingsWV& w, const VehicleSettings& s, bool front)
{
    const float hz = front ? s.frontSpringHz : s.rearSpringHz;
    // (A rear group of axles shares the rear's load: each of its wheels carries its part of it.)
    const float load = front ? s.frontWheelLoad : s.rearWheelLoad / float(std::clamp(s.rearAxles, 1, 3));
    if (load > 0.0f) {
        const float omega = 2.0f * kPi * hz;
        w.mSuspensionSpring.mMode = JPH::ESpringMode::StiffnessAndDamping;
        w.mSuspensionSpring.mStiffness = load * omega * omega;
        w.mSuspensionSpring.mDamping = 2.0f * s.damping * load * omega;
    } else {
        w.mSuspensionSpring.mMode = JPH::ESpringMode::FrequencyAndDamping;
        w.mSuspensionSpring.mFrequency = hz;
        w.mSuspensionSpring.mDamping = s.damping;
    }
}

} // namespace

Vehicle::Vehicle(PhysicsWorld& world, const VehicleSettings& settings, const glm::vec3& position,
                 const glm::quat& rotation)
    : m_world(world), m_settings(settings)
{
    // REDLINE_FOUR_WHEELS=1: every vehicle on its four corners only, single tyres (as before the tandems and duals, to compare).
    static const bool fourOnly = [] {
        const char* e = std::getenv("REDLINE_FOUR_WHEELS");
        return e && e[0] == '1';
    }();
    // (Its tyres then carry what the pairs and the tandem did: rated for it, or they'd all burst.)
    const float fourOnlyFront = fourOnly && settings.frontDuals ? 2.0f : 1.0f;
    const float fourOnlyRear = fourOnly ? float(std::clamp(settings.rearAxles, 1, 3)) * (settings.rearDuals ? 2.0f : 1.0f) : 1.0f;
    if (fourOnly) {
        m_settings.rearAxles = 1;
        m_settings.frontDuals = m_settings.rearDuals = false;
    }
    const VehicleSettings& s = m_settings;
    const int rearAxles = std::clamp(s.rearAxles, 1, 3);
    m_wheelCount = 2 + 2 * rearAxles;
    for (int i = 0; i < m_wheelCount; ++i) // (a snowmobile starts on its runners' take on bare ground)
        setWheelSurface(i, m_tyreSurface[size_t(i)]);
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
    m_world.setSoftUnderside(m_body, floorOf(s));

    // --- Wheels ---
    JPH::VehicleConstraintSettings vc;
    vc.mUp = JPH::Vec3::sAxisY();
    vc.mForward = JPH::Vec3::sAxisZ();
    vc.mMaxPitchRollAngle = std::clamp(s.maxPitchRollDegrees, 5.0f, 180.0f) * kPi / 180.0f; // 180: cars can roll over
    if (s.axleLoadSprings && s.frontWheelLoad <= 0.0f && s.rearWheelLoad <= 0.0f && s.wheelbase > 0.5f && !s.trailer) {
        const float front = std::clamp(0.5f + s.centerOfMassForward / s.wheelbase, 0.2f, 0.8f);
        m_settings.frontWheelLoad = s.mass * front * 0.5f;
        m_settings.rearWheelLoad = s.mass * (1.0f - front) * 0.5f;
    }
    const float minLength = 0.06f;
    const float maxLength = minLength + s.suspensionTravel;
    for (int i = 0; i < m_wheelCount; ++i) {
        const bool front = i < 2, left = (i % 2) == 0;
        // Which axle of the rear group (0 = its front one): they stand rearAxleSpread apart about the rear axle's place.
        const int groupAxle = front ? 0 : (i - 2) / 2;
        const float groupAt = front ? 0.0f : s.rearAxleSpread * (0.5f * float(rearAxles - 1) - float(groupAxle));
        m_dual[size_t(i)] = front ? s.frontDuals : s.rearDuals;
        const float hz = front ? s.frontSpringHz : s.rearSpringHz;
        // How far the spring sinks under the car's weight, so the wheel
        // sits at the right height (centre at y = radius) when parked.
        const float sag = 9.81f / ((2.0f * kPi * hz) * (2.0f * kPi * hz));
        const float restLength = std::clamp(maxLength - sag, minLength + 0.02f, maxLength - 0.01f);
        // Springs rated per axle (axleLoadSprings): the travel is the bump plus the softer axle's sag, so the
        // stiffer axle (less sag) would have more bump than its arch was fitted for; its stop comes down to match.
        float axleMin = minLength;
        if (s.axleLoadSprings) {
            const float softHz = std::min(s.frontSpringHz, s.rearSpringHz);
            const float softSag = 9.81f / ((2.0f * kPi * softHz) * (2.0f * kPi * softHz));
            axleMin = std::clamp(minLength + (softSag - sag), minLength, restLength - 0.01f);
        }
        const float track = front ? s.frontTrack : s.rearTrack;
        const float radius = !front && s.rearWheelRadius > 0.0f ? s.rearWheelRadius : s.wheelRadius;
        const float width = !front && s.rearWheelWidth > 0.0f ? s.rearWheelWidth : s.wheelWidth;
        JPH::Ref<JPH::WheelSettingsWV> w = new JPH::WheelSettingsWV;
        w->mPosition = JPH::Vec3((left ? 0.5f : -0.5f) * track, radius + restLength,
                                 s.axleCenter + (front ? 0.5f : -0.5f) * s.wheelbase + groupAt);
        w->mSuspensionDirection = JPH::Vec3(0, -1, 0);
        w->mSteeringAxis = JPH::Vec3(0, 1, 0);
        w->mWheelUp = JPH::Vec3(0, 1, 0);
        w->mWheelForward = JPH::Vec3(0, 0, 1);
        w->mSuspensionMinLength = axleMin;
        w->mSuspensionMaxLength = maxLength;
        setSpring(*w, s, front);
        if (s.extraDroop != 0.0f && !(!front && s.rearAirRide)) {
            // Longer travel below, the spring as it was at every length it pushes at: a negative preload
            // the length of the extra, so it pushes nothing over that last stretch (Jolt's suspension
            // only ever pushes). Jolt asserts a wheel's preload isn't negative when it builds the wheel, so
            // it is set after (as the air ride sets its own). A negative extra is a droop strap: the wheel
            // stops short of the spring's free length (where a tight arch leaves no more room), the spring
            // preloaded by the same so the car still sits at its height; never past 3 cm below rest.
            const float extra = std::max(s.extraDroop, -(maxLength - restLength - 0.03f));
            w->mSuspensionMaxLength = maxLength + extra; // the preload goes on once the constraint is built (below)
        }
        if (!front && s.rearAirRide)
            m_rearTarget = m_rearLevel = restLength;
        w->mRadius = radius;
        w->mWidth = width;
        w->mMaxSteerAngle = steerLimit(s, front);
        // More braking up front, like real cars; a tandem's axles share out the rear's (the value is tuned for the whole vehicle).
        w->mMaxBrakeTorque = s.brakeTorque * (front ? 1.2f : 0.8f / float(rearAxles));
        w->mMaxHandBrakeTorque = front && !s.trailer ? 0.0f : s.handbrakeTorque; // a trailer's spring brakes hold every axle
        // A ~20 kg wheel and tyre on a car; a heavy truck's are far heavier (a 22.5 in steel wheel and
        // tyre ~90 kg) whether or not its design says so: a car's light wheel under a 1,600 Nm diesel
        // spins up faster than the 60 Hz solver can grip it back, and a 9.6 t plow sat in first,
        // its rear wheels a blur, crawling (found by the winter thread).
        const float wheelMass = std::max(s.wheelMass, s.mass / 120.0f);
        w->mInertia = 0.5f * wheelMass * radius * radius;
        m_wheelSettings[size_t(i)] = w.GetPtr();
        m_baseMaxLength[size_t(i)] = w->mSuspensionMaxLength;
        m_freeLength[size_t(i)] = maxLength;
        m_wheelRest[size_t(i)] = toGlm(w->mPosition);
        m_fullRadius[size_t(i)] = radius;
        {
            // What each tyre is rated for: its share of the weight at rest, with the usual margin. A car's tyres
            // carry about 1.6 times what they do parked (a hard bend on the outside ones stays inside that); a
            // truck's are sized to the legal axle weight, about 1.3 times a loaded one's share: leaning its whole
            // weight onto one side, or one of a dual pair gone, is past it.
            const float frontShare = std::clamp(0.5f + s.centerOfMassForward / std::max(s.wheelbase, 0.5f), 0.2f, 0.8f);
            const float atRest = (front ? (s.frontWheelLoad > 0.0f ? s.frontWheelLoad : s.mass * frontShare * 0.5f)
                                        : (s.rearWheelLoad > 0.0f ? s.rearWheelLoad : s.mass * (1.0f - frontShare) * 0.5f) / float(rearAxles)) /
                                 (m_dual[size_t(i)] ? 2.0f : 1.0f);
            // Or what a tyre of its size carries at its pressure, if that's more (a bobtail tractor's drive tyres are
            // rated for the loaded rig it pulls): about 615 kg for a 205/55 R16, 3,200 for a 295/75 R22.5 at truck pressure.
            const float bySize = 32000.0f * width * radius * radius * (s.wheelMass > 60.0f ? 1.25f : 1.0f);
            m_rating[size_t(i)] = 9.81f * (s.tyreRatedLoad > 0.0f ? s.tyreRatedLoad : std::max(bySize, 1.3f * atRest));
            m_rating[size_t(i)] *= front ? fourOnlyFront : fourOnlyRear;
        }
        // Rolling resistance: the same for the whole vehicle however many wheels it stands on (it goes with the weight,
        // which more axles only share out).
        w->mAngularDamping = 0.25f * 4.0f / float(m_wheelCount);
        // Tyre grip: peaks at a little slip, then falls off as it slides.
        m_peakLongitudinal = setCurve(w->mLongitudinalFriction, s.longitudinalGrip, VehicleSettings::defaultLongitudinalGrip(), &m_peakLongSlip);
        m_peakLateral = setCurve(w->mLateralFriction, s.lateralGrip, VehicleSettings::defaultLateralGrip(), &m_peakLatSlip);
        vc.mWheels.push_back(JPH::Ref<JPH::WheelSettings>(w.GetPtr()));
    }
    // No Jolt anti-roll bars: Jolt feeds a bar's push into the suspension constraint as a velocity
    // bias, so its "N/m" acts scaled by the wheel's effective mass. On a heavy vehicle that's
    // thousands of times too stiff and it over-corrects every step: the body rocks side to side
    // each frame (a loaded trailer bounced itself off the road pulling away). The bars are
    // applied as real forces instead, in applyAntiRollBars().

    // --- Engine, gearbox, differentials ---
    JPH::Ref<JPH::WheeledVehicleControllerSettings> cs = new JPH::WheeledVehicleControllerSettings;
    cs->mEngine.mMaxTorque = s.engineTorque;
    cs->mEngine.mMinRPM = s.idleRpm;
    cs->mEngine.mMaxRPM = s.redlineRpm;
    cs->mEngine.mInertia = s.engineInertia;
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
    m_clutch = s.clutchStrength > 0.0f ? s.clutchStrength : 12.0f;
    cs->mTransmission.mClutchStrength = m_clutch;
    auto axle = [&](int l, int r, float share) {
        JPH::VehicleDifferentialSettings d;
        d.mLeftWheel = l;
        d.mRightWheel = r;
        d.mDifferentialRatio = s.finalDrive;
        d.mLimitedSlipRatio = std::max(1.01f, s.diffLock);
        d.mEngineTorqueRatio = share;
        cs->mDifferentials.push_back(d);
    };
    if (s.trailer) {
        // Nothing drives a trailer's wheels: an idling engine with no differential to turn.
    } else switch (s.drive) {
    case DriveLayout::FrontWheel: axle(0, 1, 1.0f); break;
    case DriveLayout::RearWheel:
        // (A drive tandem: both its axles driven, through the inter-axle differential, a share each.)
        for (int a = 0; a < rearAxles; ++a)
            axle(2 + 2 * a, 3 + 2 * a, 1.0f / float(rearAxles));
        break;
    case DriveLayout::AllWheel:
        axle(0, 1, 0.4f);
        for (int a = 0; a < rearAxles; ++a)
            axle(2 + 2 * a, 3 + 2 * a, 0.6f / float(rearAxles));
        break;
    }
    cs->mDifferentialLimitedSlipRatio = std::max(1.01f, s.diffLock);
    vc.mController = cs;

    JPH::BodyLockWrite lock(m_world.system().GetBodyLockInterface(), m_body);
    m_constraint = new JPH::VehicleConstraint(lock.GetBody(), vc);
    m_controller = static_cast<JPH::WheeledVehicleController*>(m_constraint->GetController());
    if (s.extraDroop != 0.0f)
        for (int i = 0; i < m_wheelCount; ++i)
            if ((i < 2 || !s.rearAirRide) && m_wheelSettings[size_t(i)])
                m_wheelSettings[size_t(i)]->mSuspensionPreloadLength = m_freeLength[size_t(i)] - m_baseMaxLength[size_t(i)];
    // Tyre grip per axle, and a handbrake that lets the rear step out (for drifts and handbrake turns).
    m_controller->SetTireMaxImpulseCallback([this](JPH::uint wheel, float& outLong, float& outLat, float suspension,
                                                   float longFriction, float latFriction, float longSlip, float latSlip, float dt) {
        const bool front = wheel < 2;
        float grip = front ? m_settings.frontGrip : m_settings.rearGrip;
        // Grip at the slip the engine has just turned the wheel to (see the post-step callback
        // below). The slip itself stays Jolt's for the friction ellipse: this step's figure, read
        // before the tyre has pulled the wheel back, overstates it and cost every driven tyre
        // cornering grip under a little throttle.
        longFriction = std::max(longFriction, m_driveFriction[wheel]);
        float lateral = 1.0f;
        const bool abs = m_controller->GetBrakeInput() > 0.0f && m_controller->GetHandBrakeInput() == 0.0f;
        // Locked: turning much slower than the road goes by (not spinning faster: wheelspin is left to Jolt's curves).
        const float roadSpeed = std::abs(m_state.forwardSpeed);
        const float rimSpeed = std::abs(m_constraint->GetWheel(wheel)->GetAngularVelocity()) * m_settings.wheelRadius;
        if (!abs && longSlip > 0.5f && roadSpeed > 2.0f && rimSpeed < 0.5f * roadSpeed) {
            // A locked (or nearly locked) wheel slides: its grip points against the way the contact
            // patch slides over the road, which is mostly straight on (cos of the slip angle) and
            // only a little sideways (sin). So it hardly holds the axle sideways at all: why a
            // handbrake swings a car's tail out, and locked drive wheels let a trailer jackknife a tractor.
            const float lock = std::clamp((longSlip - 0.5f) / 0.4f, 0.0f, 1.0f);
            const float sliding = longFriction * std::sin(std::min(std::abs(latSlip), 1.5f)) / std::max(latFriction, 0.05f);
            lateral = glm::mix(1.0f, std::clamp(sliding, 0.08f, 1.0f), lock);
        }
        // Anti-lock brakes: under the foot brake the tyre is held near its
        // peak slip instead of skidding, so it keeps its best grip (Jolt
        // solves at 60 Hz, far too coarse to pulse the brakes for real).
        if (abs)
            longFriction = std::max(longFriction, m_peakLongitudinal);
        // A hurt tyre: the folded sidewall has hardly any cornering stiffness,
        // and a bare rim is metal skating on asphalt, until its edge bites.
        float longTyre = 1.0f, latTyre = 1.0f;
        auto hurt = [&](TyreState& tyre, float& longT, float& latT) {
            longT = latT = 1.0f;
            switch (tyre.condition) {
            case TyreCondition::Inflated: break;
            case TyreCondition::Leaking:
                longT = 0.55f + 0.45f * tyre.pressure;
                latT = 0.35f + 0.65f * tyre.pressure;
                break;
            case TyreCondition::Flat: longT = 0.55f; latT = 0.35f; break;
            case TyreCondition::Shredding: longT = 0.45f; latT = 0.3f; break;
            case TyreCondition::Rim: {
                longT = 0.4f;
                latT = 0.45f;
                // Sliding sideways on the rim at speed: the lip digs into the road and
                // grips hard, low down. That is what trips a car into a roll.
                const float v = glm::length(m_state.velocity);
                const bool dig = std::abs(latSlip) > 0.24f && v > 9.0f;
                tyre.digging = dig;
                if (dig) // the faster it slides, the deeper it bites: at 100 km/h hard enough to roll a car
                    latT = 1.2f + 2.0f * std::clamp((v - 9.0f) / 20.0f, 0.0f, 1.0f);
                break;
            }
            }
        };
        hurt(m_tyres[wheel], longTyre, latTyre);
        if (m_dual[wheel]) {
            // A dual pair: half the rubber each. One down, the good one still grips (carrying the whole corner
            // on half the tread it had), the other drags.
            float longIn = 1.0f, latIn = 1.0f;
            hurt(m_inner[wheel], longIn, latIn);
            longTyre = 0.5f * (longTyre + longIn);
            latTyre = 0.5f * (latTyre + latIn);
        }
        // Near a standstill the slips are divided by almost nothing, so they flick between 0 and
        // huge from one step to the next and the car shivers at rest. Below ~1.5 m/s, a tyre that
        // isn't spinning is treated as stuck to the road: its peak grip, whatever the slip says.
        const float crawl = std::clamp(glm::length(m_state.velocity) / 1.5f, 0.0f, 1.0f);
        if (crawl < 1.0f) {
            latFriction = glm::mix(m_peakLateral, latFriction, crawl);
            if (rimSpeed < 1.5f)
                longFriction = glm::mix(m_peakLongitudinal, longFriction, crawl);
        }
        // Combined slip (the friction ellipse): a tyre has one budget of grip. Braking or spinning
        // it hard leaves less to corner with, so heavy braking into a bend washes the front out and
        // power in a slide pushes the tail wider. Measured against each curve's peak slip: inside
        // the peaks both are free, past them cornering gets the share of the budget that the
        // direction the contact patch slips in leaves it. (Braking and drive keep theirs: Jolt
        // solves them first, and cutting them while the tyre slides sideways only fed back into
        // more wheelspin.)
        float latShare = 1.0f;
        if (lateral >= 1.0f && crawl > 0.0f) { // (a locked wheel is handled above)
            // (Past its peak a spinning or locked tyre's own curve already falls away; it doesn't
            // take ever more from cornering. Anti-lock holds it at the peak anyway.)
            const float sx = std::min(longSlip / std::max(m_peakLongSlip, 0.01f), 1.0f);
            const float sy = std::min(glm::degrees(std::abs(latSlip)) / std::max(m_peakLatSlip, 0.5f), 1.5f);
            const float total = std::sqrt(sx * sx + sy * sy);
            if (total > 0.7f) {
                const float t = glm::smoothstep(0.7f, 1.3f, total) * crawl;
                latShare = glm::mix(1.0f, std::max(sy / total, 0.6f), t);
            }
        }
        // Load sensitivity: a tyre pressed down harder grips a little less per newton (rubber
        // doesn't scale), so the outside tyres in a bend give less than the inside ones lose and
        // weight transfer costs grip: why a car with stiff roll understeers.
        float load = 1.0f;
        if (dt > 0.0f && m_settings.mass > 0.0f) {
            const float fz = suspension / dt, fz0 = m_settings.mass * 9.81f / float(m_wheelCount);
            if (fz > 1.0f)
                load = std::clamp(std::pow(fz / fz0, -0.1f), 0.88f, 1.1f);
        }
        longTyre *= load;
        latTyre *= latShare * load;
        // What the road is like under it (wet, snow, slush, ice).
        grip *= m_surface[wheel].grip;
        if (m_detached[wheel])
            grip = 0.0f;   // nothing there: the hub drags on the road
        outLong = longFriction * suspension * grip * longTyre;
        m_gripForce[wheel] = dt > 0.0f ? m_peakLongitudinal * suspension / dt * grip * longTyre : 0.0f; // for traction control
        outLat = latFriction * suspension * grip * lateral * latTyre;
        // A crawler being steered: its tracks skid sideways at their ends as it slews round (a track's lateral grip is
        // spread along its whole run, these four wheels stand at its ends, so they hold it a quarter as hard).
        if (m_settings.tracked && m_trackTurn)
            outLat *= 0.2f;
    });
    // Jolt reads the slip (and so the grip) off each wheel's speed from before this step's engine
    // torque went in. Last step's grip had just pulled a driven wheel back to road speed, so the
    // slip it saw was ~0 and so was the grip: the engine spun the wheel up unopposed, the next step
    // gripped, the one after didn't... Under power the tyres pulled on every other step only, and
    // every car got to 100 about half as hard as it should. This runs once the engine has turned
    // the wheels (and before the tyres are solved): the grip they have at that slip, if more.
    m_constraint->SetPostStepCallback([this](JPH::VehicleConstraint& c, const JPH::PhysicsStepListenerContext&) {
        const bool footBrake = m_controller->GetBrakeInput() > 0.0f;
        const JPH::Body* body = c.GetVehicleBody();
        for (JPH::uint i = 0; i < c.GetWheels().size() && i < JPH::uint(kMaxWheels); ++i) {
            m_driveFriction[i] = 0.0f;
            const JPH::Wheel* w = c.GetWheel(i);
            if (footBrake || !w->HasContact())
                continue;
            const JPH::Vec3 rel = body->GetPointVelocity(w->GetContactPosition()) - w->GetContactPointVelocity();
            const float road = rel.Dot(w->GetContactLongitudinal());
            const float rim = w->GetAngularVelocity() * w->GetSettings()->mRadius;
            if (std::abs(rim) <= std::abs(road) || rim * road < 0.0f)
                continue; // only a tread running ahead of the road, the way it goes: driving
            const float slip = std::abs(rim - road) / std::max(std::abs(road), 1e-3f);
            const float mu = static_cast<const JPH::WheelSettingsWV*>(w->GetSettings())->mLongitudinalFriction.GetValue(slip);
            if (std::isfinite(mu))
                m_driveFriction[i] = mu;
        }
    });
    // Grip comes from the tyre curves above, not from the friction of what
    // the wheel stands on (Jolt would otherwise blend in the road's friction).
    m_baseTorque = s.engineTorque;
    for (const JPH::VehicleDifferentialSettings& d : m_controller->GetDifferentials())
        m_baseDifferentials.push_back(d);
    m_constraint->SetCombineFriction([](JPH::uint, float&, float&, const JPH::Body&, const JPH::SubShapeID&) {});
    // Wheels find the road with a cast cylinder the shape of the tyre (they ride over kerbs and
    // potholes, not through them). Heavy trucks use a sphere cast as wide as the tread: with
    // their heavy wheels the cylinder cast now and then reports a contact above the axle and
    // throws the truck in the air (found on the semis, vehicle V2).
    JPH::Ref<JPH::VehicleCollisionTester> cast;
    if (s.wheelMass > 60.0f)
        cast = new JPH::VehicleCollisionTesterCastSphere(Layers::Moving, 0.5f * s.wheelWidth);
    else
        cast = new JPH::VehicleCollisionTesterCastCylinder(Layers::Moving, 0.05f);
    m_wheelFilter.self = m_body;
    cast->SetBodyFilter(&m_wheelFilter);
    for (int i = 0; i < m_wheelCount; ++i)
        m_squash[size_t(i)] = m_wheelSettings[size_t(i)] ? 0.7f * std::max(0.0f, m_wheelSettings[size_t(i)]->mRadius - rimRadius()) : 0.0f;
    m_tester = new StepAwareTester(cast, m_edges, m_squash, m_lastDt);
    m_constraint->SetVehicleCollisionTester(m_tester);
    m_world.system().AddConstraint(m_constraint);
    m_world.system().AddStepListener(m_constraint);
    lock.ReleaseLock();
    park();
    afterPhysics();
}

Vehicle::~Vehicle()
{
    m_world.clearSoftUnderside(m_body);
    m_world.system().RemoveStepListener(m_constraint);
    m_world.system().RemoveConstraint(m_constraint);
    m_constraint = nullptr;
    m_world.removeAndDestroy(m_body);
}

float Vehicle::rimRadius() const
{
    const float r = m_settings.rimRadius > 0.0f ? m_settings.rimRadius : m_settings.wheelRadius * 0.68f;
    return std::clamp(r, 0.1f, m_settings.wheelRadius - 0.03f);
}

bool Vehicle::flat(int wheel) const
{
    if (wheel < 0 || wheel >= m_wheelCount)
        return false;
    auto down = [](const TyreState& t) {
        return t.condition >= TyreCondition::Flat || (t.condition == TyreCondition::Leaking && t.pressure < 0.5f);
    };
    return down(m_tyres[size_t(wheel)]) && (!m_dual[size_t(wheel)] || down(m_inner[size_t(wheel)]));
}

std::vector<TyreEvent> Vehicle::takeTyreEvents()
{
    std::vector<TyreEvent> out;
    out.swap(m_tyreEvents);
    return out;
}

void Vehicle::shootTyre(int wheel, bool inner)
{
    if (wheel < 0 || wheel >= m_wheelCount || m_detached[size_t(wheel)] || m_bulletproof)
        return;
    inner = inner && m_dual[size_t(wheel)];
    TyreState& t = inner ? m_inner[size_t(wheel)] : m_tyres[size_t(wheel)];
    if (t.condition == TyreCondition::Inflated) {
        // Fast, the hot tyre is loaded right up: a hole lets go all at once. (So does one carrying far more than
        // it's rated for: the outside tyres of a truck leaning into a bend.)
        const float loaded = m_load[size_t(wheel)] / std::max(m_rating[size_t(wheel)] * (m_dual[size_t(wheel)] ? 2.0f : 1.0f), 1.0f);
        if (glm::length(m_state.velocity) > 20.0f || loaded > 1.1f)
            burst(wheel, inner);
        else
            t.condition = TyreCondition::Leaking;
    } else if (t.condition == TyreCondition::Leaking) {
        t.pressure = std::max(0.0f, t.pressure - 0.3f); // another hole
    }
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::puncture(int wheel, int tyre)
{
    if (wheel < 0 || wheel >= m_wheelCount || m_detached[size_t(wheel)] || !m_wheelSettings[size_t(wheel)])
        return;
    if (tyre != 1 && m_tyres[size_t(wheel)].condition < TyreCondition::Flat)
        burst(wheel, false);
    if (tyre != 0 && m_dual[size_t(wheel)] && m_inner[size_t(wheel)].condition < TyreCondition::Flat)
        burst(wheel, true);
}

void Vehicle::setTyreCondition(int wheel, TyreCondition condition, int tyre)
{
    if (wheel < 0 || wheel >= m_wheelCount || m_detached[size_t(wheel)])
        return;
    auto set = [&](TyreState& t) {
        t.condition = condition;
        t.pressure = condition == TyreCondition::Inflated ? 1.0f : condition == TyreCondition::Leaking ? 0.5f : 0.0f;
        t.wear = condition == TyreCondition::Rim ? 1.0f : 0.0f;
    };
    if (tyre != 1)
        set(m_tyres[size_t(wheel)]);
    if (tyre != 0 && m_dual[size_t(wheel)])
        set(m_inner[size_t(wheel)]);
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::deflate(int wheel)
{
    if (wheel < 0 || wheel >= m_wheelCount || m_detached[size_t(wheel)])
        return;
    TyreState& t = m_tyres[size_t(wheel)];
    if (t.condition >= TyreCondition::Flat)
        return;
    t.condition = TyreCondition::Flat;
    t.pressure = 0.0f;
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::burst(int wheel, bool inner)
{
    TyreState& t = inner && m_dual[size_t(wheel)] ? m_inner[size_t(wheel)] : m_tyres[size_t(wheel)];
    t.condition = TyreCondition::Flat;
    t.pressure = 0.0f;
    t.wear = std::max(t.wear, 0.15f);
    JPH::BodyInterface& bi = m_world.bodies();
    bi.ActivateBody(m_body);
    const WheelState& ws = m_wheels[size_t(wheel)];
    const float speed = glm::length(m_state.velocity);
    TyreEvent e;
    e.kind = TyreEventKind::Burst;
    e.wheel = wheel;
    e.inner = inner;
    e.position = ws.position;
    e.velocity = m_state.velocity;
    e.strength = speed;
    m_tyreEvents.push_back(e);
    if (speed < 3.0f)
        return;
    // The bang: the corner drops and the shredded tyre grabs, a sharp tug
    // back on that corner (the car yaws toward it, worst at the back). Its share of the whole vehicle: one tyre of
    // a semi's eighteen tugs far less than one of a car's four.
    const glm::vec3 fwd = ws.steering * glm::vec3(0, 0, 1);
    const glm::vec3 at = ws.onGround ? ws.contactPoint : ws.position;
    const float tyres = float(m_wheelCount) + float(std::count(m_dual.begin(), m_dual.begin() + m_wheelCount, true));
    const float m = m_settings.mass * 4.0f / std::max(tyres, 4.0f);
    const glm::vec3 tug = -fwd * (m * 0.025f * std::min(speed, 45.0f)) + glm::vec3(0, -m * 0.35f, 0);
    bi.AddImpulse(m_body, toJolt(tug), JPH::RVec3(toJolt(at)));
}

WheelSurface snowRunnerSurface(const WheelSurface& tyre, bool ski)
{
    const float k = std::clamp(tyre.snow, 0.0f, 1.0f);
    WheelSurface o;
    o.snow = tyre.snow;
    if (ski) {
        // Carbide runners under the skis hold a line on snow; on asphalt they skate sideways and scrape.
        o.grip = glm::mix(0.30f, 0.75f, k);
        o.rolling = glm::mix(0.12f, 0.0f, k);
    } else {
        // The track floats on loose snow (a third of a tyre's plough) and its paddles bite; on asphalt it grips well
        // enough but its slide rails rub with nothing to cool or wet them.
        o.grip = glm::mix(0.60f, 0.85f, k);
        o.rolling = glm::mix(0.10f, 0.01f, k) + tyre.rolling * 0.3f;
    }
    return o;
}

void Vehicle::setWheelSurface(int wheel, const WheelSurface& surface)
{
    if (wheel < 0 || wheel >= m_wheelCount)
        return;
    // (A rear corner's road goes to the axles behind it in its group too: the game sets the four corners.)
    if (wheel == 2 || wheel == 3)
        for (int k = wheel + 2; k < m_wheelCount; k += 2)
            setWheelSurface(k, surface);
    WheelSurface s = surface;
    s.grip = std::clamp(s.grip, 0.0f, 2.0f);
    s.rolling = std::clamp(s.rolling, 0.0f, 1.0f);
    m_tyreSurface[size_t(wheel)] = s;
    if (m_settings.snowRunner)
        s = snowRunnerSurface(s, wheel < 2);
    m_surface[size_t(wheel)] = s;
}

// A tyre run square into a kerb's corner: faster than this (m/s into it) it pinches and leaks,
// and faster again it bursts (a 18 cm kerb: about 60 and 90 km/h).
constexpr float kKerbPinch = 16.0f;
constexpr float kKerbBurst = 25.0f;

void Vehicle::stepTyre(TyreState& t, int i, bool inner, float heat, float dt, float roll)
{
    const WheelState& ws = m_wheels[size_t(i)];
    switch (t.condition) {
    case TyreCondition::Inflated: break;
    case TyreCondition::Leaking:
        t.pressure -= dt * 0.45f;
        t.wear += dt * heat * (1.0f - std::max(t.pressure, 0.0f));
        if (t.pressure <= 0.04f) {
            t.pressure = 0.0f;
            t.condition = TyreCondition::Flat;
        }
        break;
    case TyreCondition::Flat:
        t.wear += dt * heat;
        if (t.wear >= 1.0f) {
            t.condition = TyreCondition::Shredding;
            t.wear = 0.0f;
        }
        break;
    case TyreCondition::Shredding: {
        const int before = int(t.wear * 6.0f);
        t.wear += dt * (0.06f + heat * 3.0f) * (ws.onGround ? 1.0f : 0.2f);
        const int after = int(std::min(t.wear, 0.999f) * 6.0f);
        if (after > before && roll > 2.0f) {
            TyreEvent e;
            e.kind = TyreEventKind::Shed;
            e.wheel = i;
            e.inner = inner;
            e.position = ws.position;
            e.velocity = m_state.velocity;
            e.strength = roll;
            m_tyreEvents.push_back(e);
        }
        if (t.wear >= 1.0f) {
            t.condition = TyreCondition::Rim;
            t.wear = 1.0f;
            TyreEvent e;
            e.kind = TyreEventKind::RimDown;
            e.wheel = i;
            e.inner = inner;
            e.position = ws.position;
            e.velocity = m_state.velocity;
            e.strength = roll;
            m_tyreEvents.push_back(e);
        }
        break;
    }
    case TyreCondition::Rim: break;
    }
}

void Vehicle::updateTyres(float dt)
{
    JPH::BodyInterface& bi = m_world.bodies();
    const float rim = rimRadius();
    const float roll = std::abs(m_state.forwardSpeed);
    const float load = m_settings.mass * 9.81f / float(m_wheelCount);
    const glm::quat body = m_state.rotation;
    const glm::vec3 side = body * glm::vec3(1, 0, 0); // toward the car's left
    for (int i = 0; i < m_wheelCount; ++i) {
        TyreState& t = m_tyres[size_t(i)];
        WheelState& ws = m_wheels[size_t(i)];
        const bool dual = m_dual[size_t(i)];
        m_tripCooldown[size_t(i)] = std::max(0.0f, m_tripCooldown[size_t(i)] - dt);
        if (m_detached[size_t(i)] || !m_wheelSettings[size_t(i)]) {
            t.sparking = t.digging = false;
            continue;
        }
        // Heat and damage from running on it: grows with the square of speed,
        // so a flat survives a slow limp home but tears apart on the motorway.
        const float heat = 0.02f * (roll / 10.0f) * (roll / 10.0f) * (ws.onGround ? 1.0f : 0.0f);
        stepTyre(t, i, false, heat, dt, roll);
        if (dual)
            stepTyre(m_inner[size_t(i)], i, true, heat, dt, roll);

        // Overloaded (vehicle tyres, 01-02): a tyre carrying well past its rating flexes its sidewall hot, and kept up
        // (a truck leaning its weight onto the outside in a fast bend, or left on one of its dual pair) it lets go.
        // Its load is read through a short filter: a landing's spike, or a kerb's, isn't what heats it.
        {
            const float k = std::min(1.0f, dt / 0.2f);
            m_loadSmooth[size_t(i)] += (m_load[size_t(i)] - m_loadSmooth[size_t(i)]) * k;
            const bool upOut = t.condition == TyreCondition::Inflated, upIn = dual && m_inner[size_t(i)].condition == TyreCondition::Inflated;
            const int carrying = (upOut ? 1 : 0) + (upIn ? 1 : 0);
            const float per = carrying ? m_loadSmooth[size_t(i)] / float(carrying) : 0.0f;
            const float over = per / std::max(m_rating[size_t(i)], 1.0f);
            const float fast = std::clamp(roll / 15.0f, 0.0f, 1.5f); // (standing, it doesn't flex: no heat)
            if (carrying && over > 1.2f && ws.onGround)
                // (Slowly a little past it, a shot tyre's partner: seconds. Twice its rating, a rolling truck's outside
                // tyres: its sidewall folds and it goes in a third of a second.)
                m_overload[size_t(i)] += dt * (over - 1.2f) * (0.6f + 3.0f * (over - 1.2f)) * fast;
            else
                m_overload[size_t(i)] = std::max(0.0f, m_overload[size_t(i)] - dt * 0.05f);
            if (m_overload[size_t(i)] >= 1.0f && !m_bulletproof) {
                m_overload[size_t(i)] = 0.0f;
                // (Of a dual pair the outer one takes the lean; the inner if the outer's already gone.)
                burst(i, !upOut);
            }
        }

        // How tall the wheel stands now.
        const float full = m_fullRadius[size_t(i)];
        auto standing = [&](const TyreState& tt) {
            switch (tt.condition) {
            case TyreCondition::Inflated: return full;
            case TyreCondition::Leaking:
            case TyreCondition::Flat: return rim + (full - rim) * (0.25f + 0.75f * std::max(tt.pressure, 0.0f));
            case TyreCondition::Shredding: return rim + (full - rim) * 0.25f * (1.0f - std::clamp(tt.wear, 0.0f, 1.0f));
            case TyreCondition::Rim: return rim;
            }
            return full;
        };
        float r = standing(t);
        if (dual) {
            // The good one of a pair holds the wheel up (squashed a little more under the whole load).
            const float rIn = standing(m_inner[size_t(i)]);
            const float best = std::max(r, rIn);
            r = std::min(r, rIn) < full - 0.01f && best >= full - 0.001f ? full - 0.012f : best;
        }
        JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(i)];
        if (std::abs(w.mRadius - r) > 0.001f)
            w.mRadius = r;
        ws.radius = r;
        t.sparking = t.condition == TyreCondition::Rim && ws.onGround && roll > 3.0f && (!dual || m_inner[size_t(i)].condition == TyreCondition::Rim);
        if (t.condition != TyreCondition::Rim)
            t.digging = false;

        // Rolling drag of a hurt tyre (a folded sidewall, flailing rubber, a
        // grinding rim), at that corner: it slows the car and pulls it toward
        // the bad side.
        auto drag = [](const TyreState& tt) {
            switch (tt.condition) {
            case TyreCondition::Inflated: return 0.0f;
            case TyreCondition::Leaking: return 0.015f + 0.085f * (1.0f - std::max(tt.pressure, 0.0f));
            case TyreCondition::Flat: return 0.10f;
            case TyreCondition::Shredding: return 0.16f;
            case TyreCondition::Rim: return 0.30f;
            }
            return 0.0f;
        };
        float crr = dual ? 0.5f * (drag(t) + drag(m_inner[size_t(i)])) : drag(t);
        crr += m_surface[size_t(i)].rolling; // snow and slush to plough through
        if (crr > 0.0f && ws.onGround) {
            const glm::vec3 fwd = ws.steering * glm::vec3(0, 0, 1);
            const glm::vec3 pv = toGlm(bi.GetPointVelocity(m_body, JPH::RVec3(toJolt(ws.contactPoint))));
            const float along = glm::dot(pv, fwd);
            if (std::abs(along) > 0.3f) {
                const float f = crr * load * std::clamp(std::abs(along) / 2.0f, 0.0f, 1.0f);
                bi.AddForce(m_body, toJolt(-fwd * (along > 0.0f ? f : -f)), JPH::RVec3(toJolt(ws.contactPoint)));
            }
        }

        // Head on into a step's corner (the wheel tester saw it): the jolt goes through the tyre,
        // and hard enough it pinches the tube-less sidewall on the rim or pops it off the bead.
        if (glm::dot(m_edges[size_t(i)], m_edges[size_t(i)]) > 0.0f) {
            glm::vec3 n = m_edges[size_t(i)];
            m_edges[size_t(i)] = glm::vec3(0.0f);
            n.y = 0.0f;
            if (glm::length(n) > 0.05f && ws.onGround && m_tripCooldown[size_t(i)] <= 0.0f) {
                n = glm::normalize(n);
                const glm::vec3 pv = toGlm(bi.GetPointVelocity(m_body, JPH::RVec3(toJolt(ws.position))));
                const float into = -glm::dot(pv, n);
                if (into > 4.0f) {
                    m_tripCooldown[size_t(i)] = 0.35f;
                    TyreEvent e;
                    e.kind = TyreEventKind::KerbTrip;
                    e.wheel = i;
                    e.position = ws.contactPoint;
                    e.velocity = pv;
                    e.strength = into;
                    m_tyreEvents.push_back(e);
                    if (t.condition == TyreCondition::Inflated && !m_bulletproof) {
                        if (into > kKerbBurst)
                            burst(i);
                        else if (into > kKerbPinch)
                            t.condition = TyreCondition::Leaking;
                    }
                }
            }
        }

        // Tripped: sliding sideways into a kerb (or any low step), the tyre
        // stops dead at road level while the body carries on above it, so the
        // car rolls over the kerb. A wall that reaches up to the body isn't a
        // trip: the body hits it instead.
        if (!ws.onGround || m_tripCooldown[size_t(i)] > 0.0f)
            continue;
        const glm::vec3 pv = toGlm(bi.GetPointVelocity(m_body, JPH::RVec3(toJolt(ws.position))));
        const float lat = glm::dot(pv, side);
        if (std::abs(lat) < 2.5f)
            continue;
        const bool leftWheel = (i % 2) == 0;
        if ((lat > 0.0f) != leftWheel)
            continue; // only the leading side's wheels meet the kerb
        glm::vec3 dir = side * (lat > 0.0f ? 1.0f : -1.0f);
        dir.y = 0.0f;
        if (glm::length(dir) < 0.3f)
            continue; // already on its side
        dir = glm::normalize(dir);
        const float reach = m_settings.wheelWidth * 0.5f + std::abs(lat) * dt * 2.0f + 0.1f;
        glm::vec3 low = ws.position;
        low.y = ws.contactPoint.y + 0.06f;
        const RayHit kerb = m_world.castRay(low, low + dir * reach);
        if (!kerb.hit || kerb.fraction <= 0.0f || std::abs(kerb.normal.y) > 0.5f || glm::dot(kerb.normal, dir) > -0.5f)
            continue;
        glm::vec3 high = low;
        high.y += 0.45f;
        if (m_world.castRay(high, high + dir * (reach + 0.25f)).hit)
            continue; // a wall, not a kerb
        glm::vec3 n = kerb.normal;
        n.y = 0.0f;
        n = glm::normalize(n);
        const float into = -glm::dot(pv, n);
        if (into < 2.5f)
            continue;
        const float j = 0.45f * m_settings.mass * into;
        bi.AddImpulse(m_body, toJolt(n * j), JPH::RVec3(toJolt(kerb.point)));
        m_tripCooldown[size_t(i)] = 0.35f;
        TyreEvent e;
        e.kind = TyreEventKind::KerbTrip;
        e.wheel = i;
        e.position = kerb.point;
        e.velocity = pv;
        e.strength = into;
        m_tyreEvents.push_back(e);
        // A kerb hit that hard can pop the tyre off its bead.
        if (into > 9.0f && t.condition == TyreCondition::Inflated)
            burst(i);
    }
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
    m_world.setSoftUnderside(m_body, floorOf(s)); // (a crushed floor may hang lower)
}

void Vehicle::setLoad(float mass, float centerOfMassHeight, float centerOfMassForward)
{
    if (mass <= 0.0f)
        return;
    VehicleSettings s = m_settings;
    s.mass = mass;
    s.centerOfMassHeight = centerOfMassHeight;
    s.centerOfMassForward = centerOfMassForward;
    JPH::RefConst<JPH::Shape> shape = makeBodyShape(s);
    if (!shape)
        return;
    JPH::BodyInterface& bi = m_world.bodies();
    bi.SetShape(m_body, shape, false, JPH::EActivation::Activate);
    {
        JPH::BodyLockWrite lock(m_world.system().GetBodyLockInterface(), m_body);
        if (lock.Succeeded()) {
            JPH::MassProperties mp = shape->GetMassProperties();
            mp.ScaleToMass(mass);
            lock.GetBody().GetMotionProperties()->SetMassProperties(JPH::EAllowedDOFs::All, mp);
            lock.GetBody().SetUserData(uint64_t(mass * 1000.0f));
        }
    }
    m_settings = s;
}

void Vehicle::retune(const VehicleSettings& in)
{
    VehicleSettings s = in;
    // What can't change on a live car keeps its old value.
    s.mass = m_settings.mass;
    s.hullPoints = m_settings.hullPoints;
    s.extraBoxes = m_settings.extraBoxes;
    s.centerOfMassHeight = m_settings.centerOfMassHeight;
    s.centerOfMassForward = m_settings.centerOfMassForward;
    s.wheelbase = m_settings.wheelbase;
    s.axleCenter = m_settings.axleCenter;
    s.frontTrack = m_settings.frontTrack;
    s.rearTrack = m_settings.rearTrack;
    s.wheelRadius = m_settings.wheelRadius;
    s.wheelWidth = m_settings.wheelWidth;
    s.rearWheelRadius = m_settings.rearWheelRadius;
    s.rearWheelWidth = m_settings.rearWheelWidth;
    s.wheelMass = m_settings.wheelMass;
    s.suspensionTravel = m_settings.suspensionTravel;
    s.rideHeight = m_settings.rideHeight;
    s.drive = m_settings.drive;
    s.trailer = m_settings.trailer;
    s.dolly = m_settings.dolly;
    s.frontWheelLoad = m_settings.frontWheelLoad;
    s.rearWheelLoad = m_settings.rearWheelLoad;
    s.rearAirRide = m_settings.rearAirRide;
    s.landingGearReach = m_settings.landingGearReach;
    s.snowRunner = m_settings.snowRunner;
    if (s.clutchStrength <= 0.0f)
        s.clutchStrength = m_settings.clutchStrength;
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
    for (int i = 0; i < m_wheelCount; ++i) {
        JPH::WheelSettingsWV* w = m_wheelSettings[size_t(i)];
        if (!w)
            continue;
        const bool front = i < 2;
        setSpring(*w, s, front);
        w->mMaxSteerAngle = steerLimit(s, front);
        if (!m_detached[size_t(i)]) {
            w->mMaxBrakeTorque = s.brakeTorque * (front ? 1.2f : 0.8f / float(std::max(1, m_wheelCount / 2 - 1)));
            w->mMaxHandBrakeTorque = front && !s.trailer ? 0.0f : s.handbrakeTorque;
        }
        m_peakLongitudinal = setCurve(w->mLongitudinalFriction, s.longitudinalGrip, VehicleSettings::defaultLongitudinalGrip(), &m_peakLongSlip);
        m_peakLateral = setCurve(w->mLateralFriction, s.lateralGrip, VehicleSettings::defaultLateralGrip(), &m_peakLatSlip);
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
    const float clutch = m_settings.clutchStrength > 0.0f ? m_settings.clutchStrength : 12.0f;
    m_clutch = noDrive ? 0.001f : clutch * std::clamp(d.clutch, 0.05f, 1.0f);
    t.mClutchStrength = m_clutch;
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
    if (diffs.empty() && !m_baseDifferentials.empty())
        diffs.push_back(m_baseDifferentials.front()); // nothing joined: the clutch above is open, the engine just revs
    else
        for (JPH::VehicleDifferentialSettings& df : diffs) {
            df.mDifferentialRatio = m_settings.finalDrive;
            df.mEngineTorqueRatio /= std::max(share, 1e-3f);
        }
    if (diffs.size() == 1)
        diffs.front().mEngineTorqueRatio = 1.0f;
    // A bent rack: less lock either way (a trailer has none).
    for (int i = 0; i < 4 && !m_settings.trailer; ++i)
        if (JPH::WheelSettingsWV* w = m_wheelSettings[size_t(i)])
            w->mMaxSteerAngle = steerLimit(m_settings, i < 2) * std::clamp(d.steering, 0.2f, 1.0f);
}

void Vehicle::setEnginePower(float fraction)
{
    m_enginePower = std::clamp(fraction, 0.0f, 1.0f);
    m_controller->GetEngine().mMaxTorque = m_baseTorque * m_enginePower;
}

void Vehicle::setWheelAlignment(int wheel, const glm::vec3& offset, const glm::quat& tilt)
{
    if (wheel < 0 || wheel >= m_wheelCount || !m_wheelSettings[size_t(wheel)])
        return;
    JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(wheel)];
    m_alignOffset[size_t(wheel)] = offset;
    w.mPosition = toJolt(m_wheelRest[size_t(wheel)] + offset + glm::vec3(0.0f, m_beam[size_t(wheel)], 0.0f));
    w.mWheelForward = toJolt(glm::normalize(tilt * glm::vec3(0, 0, 1)));
    w.mWheelUp = toJolt(glm::normalize(tilt * glm::vec3(0, 1, 0)));
    w.mSteeringAxis = w.mWheelUp;
    m_wheelTilt[size_t(wheel)] = tilt;
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::detachWheel(int wheel)
{
    if (wheel < 0 || wheel >= m_wheelCount || m_detached[size_t(wheel)] || !m_wheelSettings[size_t(wheel)])
        return;
    m_detached[size_t(wheel)] = true;
    // The hub's stub (a few cm of brake disc) is all that's left to stand on.
    JPH::WheelSettingsWV& w = *m_wheelSettings[size_t(wheel)];
    w.mRadius = std::max(0.1f, w.mRadius * 0.45f);
    w.mMaxBrakeTorque = 0.0f;
    w.mMaxHandBrakeTorque = 0.0f;
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::rollWheelsAt(float forwardSpeed)
{
    for (JPH::uint i = 0; i < m_constraint->GetWheels().size(); ++i) {
        JPH::Wheel* w = m_constraint->GetWheel(i);
        w->SetAngularVelocity(forwardSpeed / w->GetSettings()->mRadius);
    }
}

void Vehicle::gearFor(float forwardSpeed)
{
    JPH::VehicleTransmission& t = m_controller->GetTransmission();
    if (forwardSpeed < 1.0f || t.mGearRatios.empty())
        return;
    const float drive = forwardSpeed / m_settings.wheelRadius * m_settings.finalDrive * 60.0f / (2.0f * kPi);
    int gear = 1;
    while (gear < int(t.mGearRatios.size()) && drive * t.mGearRatios[size_t(gear - 1)] > 0.8f * m_settings.shiftUpRpm)
        ++gear;
    t.Set(gear, 1.0f);
    m_controller->GetEngine().SetCurrentRPM(drive * t.mGearRatios[size_t(gear - 1)]);
}

void Vehicle::teleport(const glm::vec3& position, const glm::quat& rotation)
{
    m_rollingOn = false; // put down standing still
    JPH::BodyInterface& bi = m_world.bodies();
    bi.SetPositionAndRotation(m_body, toJolt(position), toJolt(rotation), JPH::EActivation::Activate);
    bi.SetLinearAndAngularVelocity(m_body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    afterPhysics();
}

void Vehicle::lowerLandingGear(bool down)
{
    if (down == m_gearDown || m_settings.landingGearReach <= 0.0f || m_settings.extraBoxes.empty())
        return;
    m_gearDown = down;
    VehicleSettings s = m_settings;
    if (down) { // the legs reach on down to the road (their top stays put)
        auto& [centre, half] = s.extraBoxes[0];
        centre.y -= 0.5f * m_settings.landingGearReach;
        half.y += 0.5f * m_settings.landingGearReach;
    }
    m_world.bodies().SetShape(m_body, makeBodyShape(s), false, JPH::EActivation::Activate);
}

void Vehicle::applyScrapes()
{
    m_scrapes.clear();
    m_world.scrapesOf(m_body, m_scrapes);
    if (m_scrapes.empty())
        return;
    // The floor and the bumper's lip, pushed into the ledge: they bear the car's weight on a
    // couple of centimetres of give, but more than about twice its weight crushes them (pressed
    // steel, plastic and the crossmember behind) rather than lifting the car. Whatever the ledge
    // pushes, it drags back too: steel and plastic scraping over concrete.
    constexpr float kGive = 0.025f;  // m sunk under the car's own weight
    constexpr float kCrush = 2.2f;   // the most the floor passes on, in the car's weight
    constexpr float kScrape = 0.5f;  // sliding friction of the floor on concrete
    const float weight = m_settings.mass * 9.81f;
    JPH::BodyInterface& bi = m_world.bodies();
    glm::vec3 at{0.0f}, push{0.0f};
    float depth = 0.0f;
    for (const Scrape& sc : m_scrapes) {
        at += sc.point;
        push += sc.push;
        depth = std::max(depth, sc.depth);
    }
    at /= float(m_scrapes.size());
    if (glm::length(push) < 1e-4f)
        return;
    push = glm::normalize(push);
    const glm::vec3 v = toGlm(bi.GetPointVelocity(m_body, JPH::RVec3(toJolt(at))));
    const float closing = -glm::dot(v, push);
    const float k = weight / kGive;
    const float c = 2.0f * 0.7f * std::sqrt(k * m_settings.mass); // well damped: it crushes, it doesn't bounce
    const float n = std::clamp(k * depth + c * closing, 0.0f, kCrush * weight);
    glm::vec3 slide = v - push * glm::dot(v, push);
    const float sv = glm::length(slide);
    glm::vec3 f = push * n;
    if (sv > 1e-3f)
        f -= slide / sv * std::min(kScrape * n, m_settings.mass * sv / std::max(m_lastDt, 1e-3f) * 0.5f);
    bi.ActivateBody(m_body);
    bi.AddForce(m_body, toJolt(f), JPH::RVec3(toJolt(at)));
}

void Vehicle::applyAntiRollBars()
{
    // Each axle's bar twists by the difference in its two springs' lengths and pushes the
    // compressed side's body corner up and pulls the other side's down by as much (N per m of
    // difference). It can't pull more than a wheel carries: past that the light wheel lifts.
    // (Each axle of a rear group has its bar, the rear's stiffness shared between them.)
    const float rearK = m_settings.antiRollStiffness * m_settings.rearAntiRollShare / float(m_wheelCount / 2 - 1);
    const float k[kMaxWheels / 2] = {m_settings.antiRollStiffness, rearK, rearK, rearK};
    JPH::BodyInterface& bi = m_world.bodies();
    const glm::vec3 up = m_state.rotation * glm::vec3(0, 1, 0);
    const float dt = std::max(m_lastDt, 1e-4f);
    bool pushed = false;
    for (int axle = 0; axle < m_wheelCount / 2; ++axle) {
        const int l = axle * 2, r = l + 1;
        if (k[axle] <= 0.0f || m_detached[size_t(l)] || m_detached[size_t(r)] || !m_wheelSettings[size_t(l)] || !m_wheelSettings[size_t(r)])
            continue;
        const JPH::Wheel* wl = m_constraint->GetWheel(JPH::uint(l));
        const JPH::Wheel* wr = m_constraint->GetWheel(JPH::uint(r));
        if (!wl->HasContact() || !wr->HasContact())
            continue; // one wheel in the air: the bar has nothing to push against
        // + : the left spring is the shorter (more compressed) one.
        // Below a couple of millimetres of difference the springs are only settling from step to step
        // (straight-line braking, a flat road): the bar leaves that alone rather than chatter at it.
        const float diff = wr->GetSuspensionLength() - wl->GetSuspensionLength();
        float f = k[axle] * std::copysign(std::max(std::abs(diff) - 0.002f, 0.0f), diff);
        const float lightLoad = (f > 0.0f ? wr : wl)->GetSuspensionLambda() / dt; // the extended side's spring force
        f = std::clamp(f, -std::max(lightLoad, 0.0f), std::max(lightLoad, 0.0f));
        if (std::abs(f) < 1.0f)
            continue;
        bi.AddForce(m_body, toJolt(up * f), JPH::RVec3(toJolt(m_wheels[size_t(l)].contactPoint)));
        bi.AddForce(m_body, toJolt(-up * f), JPH::RVec3(toJolt(m_wheels[size_t(r)].contactPoint)));
        pushed = true;
    }
    if (pushed)
        bi.ActivateBody(m_body);
}

// A tandem's (or tridem's) axles share out their load (vehicle tyres, 01-02): a walking beam or a four-spring rig with
// an equaliser between the axles on each side, so one axle can't stand on the road while the next hangs in the air (a
// bobtail tractor's front drive axle carried three times its partner's load, overloaded its tyres and lifted off under
// power). The beam rocks until its ends carry the same: each wheel's mount rises a little when it carries more than its
// side's share and drops when it carries less, a fifth of a second to settle, within the beam's travel.
void Vehicle::equaliseTandem(float dt)
{
    if (m_wheelCount <= 4 || dt <= 0.0f)
        return;
    const float rearShare = 1.0f / float(m_wheelCount / 2 - 1);
    const float load = m_settings.rearWheelLoad > 0.0f ? m_settings.rearWheelLoad * rearShare : m_settings.mass / float(m_wheelCount);
    const float omega = 2.0f * kPi * m_settings.rearSpringHz;
    const float k = std::max(load * omega * omega, 1.0f); // N/m: a wheel's spring
    bool moved = false;
    for (int side = 0; side < 2; ++side) {
        float sum = 0.0f;
        int n = 0;
        for (int i = 2 + side; i < m_wheelCount; i += 2)
            if (!m_detached[size_t(i)]) {
                sum += m_load[size_t(i)];
                ++n;
            }
        if (n < 2)
            continue;
        const float mean = sum / float(n);
        for (int i = 2 + side; i < m_wheelCount; i += 2) {
            if (m_detached[size_t(i)] || !m_wheelSettings[size_t(i)])
                continue;
            const float beam = std::clamp(m_beam[size_t(i)] + dt * 5.0f * (m_load[size_t(i)] - mean) / k, -0.12f, 0.12f);
            if (std::abs(beam - m_beam[size_t(i)]) < 1e-5f)
                continue;
            m_beam[size_t(i)] = beam;
            m_wheelSettings[size_t(i)]->mPosition = toJolt(m_wheelRest[size_t(i)] + m_alignOffset[size_t(i)] + glm::vec3(0.0f, beam, 0.0f));
            moved = true;
        }
    }
    if (moved)
        m_world.bodies().ActivateBody(m_body);
}

void Vehicle::levelAirRide(float dt)
{
    if (!m_settings.rearAirRide)
        return;
    // The levelling valve: watches the axle's average spring length through a slow filter (so it
    // doesn't fight bumps or body roll), and lets air in or out of the bags to bring it back to the
    // ride height. Quick for the first moments (a trailer just dropped on the fifth wheel).
    m_levelClock += dt;
    float sum = 0.0f;
    int n = 0;
    for (int i = 2; i < m_wheelCount; ++i) {
        const JPH::Wheel* w = m_constraint->GetWheel(JPH::uint(i));
        if (w->HasContact()) {
            sum += w->GetSuspensionLength();
            ++n;
        }
    }
    if (n == 0)
        return;
    const float now = sum / float(n);
    // Slow on purpose: a valve that chased the springs' own bounce would pump it up (real ones
    // have a few seconds' delay for the same reason).
    const bool settling = m_levelClock < 3.0f;
    const float tau = settling ? 0.5f : 2.0f;
    m_rearLevel += (now - m_rearLevel) * std::min(dt / tau, 1.0f);
    const float gain = settling ? 1.2f : 0.5f;      // preload per second per metre off
    const float rate = settling ? 0.25f : 0.06f;    // the most the bags fill or dump per second
    const float err = m_rearTarget - m_rearLevel;  // + : sitting too low, pump up
    // A real valve has a dead band: within a few millimetres of ride height it leaves the bags
    // alone (and so does this, which lets a parked rig go to sleep).
    if (std::abs(err) < 0.004f)
        return;
    const float preload = std::clamp(m_rearPreload + std::clamp(err * gain, -rate, rate) * dt, 0.0f, 1.0f);
    if (preload == m_rearPreload)
        return;
    m_rearPreload = preload;
    for (int i = 2; i < m_wheelCount; ++i)
        m_wheelSettings[size_t(i)]->mSuspensionPreloadLength = m_rearPreload;
    // The bags must lift the body as they fill. A sleeping body doesn't see a new spring until
    // something wakes it, and then all the air pumped in meanwhile kicked it off the ground at
    // once (a parked rig leapt into the air the moment it pulled away).
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::moveLift(float dt)
{
    const float most = std::max(m_settings.liftFront, m_settings.liftRear);
    if (most <= 0.0f || dt <= 0.0f)
        return;
    const float kmh = std::abs(m_state.forwardSpeed) * 3.6f;
    float target = m_lift;
    if (kmh > m_settings.liftKmh)
        target = 0.0f;                 // up to speed: down to its own height
    else if (kmh > 1.0f && kmh < m_settings.liftKmh - 10.0f)
        target = 1.0f;                 // creeping about town: up
    const float step = 0.015f / most * dt; // ~1.5 cm a second
    const float lift = m_lift + std::clamp(target - m_lift, -step, step);
    if (lift == m_lift)
        return;
    m_lift = lift;
    for (int i = 0; i < m_wheelCount; ++i) {
        if (i >= 2 && m_settings.rearAirRide)
            continue;
        // The whole travel moves down with the lift (the body rides that much higher on the same spring and
        // damper), so the wheel hangs as far below the lifted body as below the lowered one.
        const float up = (i < 2 ? m_settings.liftFront : m_settings.liftRear) * m_lift;
        m_wheelSettings[size_t(i)]->mSuspensionMaxLength = m_baseMaxLength[size_t(i)] + up;
        m_wheelSettings[size_t(i)]->mSuspensionPreloadLength = m_freeLength[size_t(i)] - m_baseMaxLength[size_t(i)];
    }
    m_world.bodies().ActivateBody(m_body);
}

void Vehicle::park()
{
    m_parked = true;
    levelAirRide(m_lastDt);
    m_steer = 0.0f;
    // Nobody at the wheel of a car that was moving (the driver thrown out, or jumped): it rolls on
    // in gear with its brakes off, slowed by the engine and the road, until it has all but stopped.
    // Pulling the handbrake there locked the back wheels at speed and spun it round.
    if (m_rollingOn && std::abs(m_state.forwardSpeed) < 1.0f)
        m_rollingOn = false;
    m_controller->SetDriverInput(0.0f, 0.0f, 0.0f, m_rollingOn ? 0.0f : 1.0f);
    if (m_rollingOn) {
        JPH::BodyInterface& bi = m_world.bodies();
        const glm::vec3 v = toGlm(bi.GetLinearVelocity(m_body));
        const float vv = glm::length(v);
        if (vv > 1.0f)
            bi.AddForce(m_body, toJolt(-v * (0.5f * kAirDensity * m_settings.dragCoefficient * m_settings.frontalArea * vv)));
        engineBraking();
    }
    updateTyres(m_lastDt);
    applyScrapes();
    applyAntiRollBars();
    equaliseTandem(m_lastDt);
}

float Vehicle::brakeInput() const { return m_controller->GetBrakeInput(); }

void Vehicle::tow(const Vehicle& tractor, float dt)
{
    m_lastDt = std::clamp(dt, 1e-4f, 0.1f);
    updateTyres(m_lastDt);
    applyScrapes();
    applyAntiRollBars();
    equaliseTandem(m_lastDt);
    levelAirRide(m_lastDt);
    m_steer = 0.0f;
    if (tractor.parked()) {
        m_parked = true;
        m_controller->SetDriverInput(0.0f, 0.0f, 0.0f, 1.0f); // spring brakes on
        return;
    }
    m_parked = false;
    // The air line: the trailer's brakes apply with the tractor's pedal (a touch
    // later and a touch harder on a real rig; the same here, which keeps it straight).
    const float brake = tractor.brakeInput();
    if (m_settings.dolly) {
        // The turntable turns its axle the way the drawbar pulls it: the way the axle's middle is moving, seen
        // from the cart (rolling, its tyres don't slide sideways). Held where it was at a standstill.
        JPH::BodyInterface& b = m_world.bodies();
        const glm::vec3 axle = m_state.position + m_state.rotation * glm::vec3(0.0f, m_settings.wheelRadius, m_settings.axleCenter + 0.5f * m_settings.wheelbase);
        const glm::vec3 v = glm::inverse(m_state.rotation) * toGlm(b.GetPointVelocity(m_body, JPH::RVec3(toJolt(axle))));
        if (std::abs(v.z) > 0.3f) {
            const float lock = std::max(m_settings.maxSteerDegrees, 1.0f) * kPi / 180.0f;
            const float left = std::atan2(v.x, std::abs(v.z)); // + = moving off to its left
            m_dollySteer = std::clamp(-left / lock, -1.0f, 1.0f);
        }
        m_steer = m_dollySteer;
    }
    m_controller->SetDriverInput(0.0f, m_steer, brake, 0.0f);
    m_state.throttle = 0.0f;
    m_state.braking = brake > 0.0f && std::abs(m_state.forwardSpeed) > 0.5f;
    JPH::BodyInterface& bi = m_world.bodies();
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(m_body));
    const float vv = glm::length(v);
    if (vv > 1.0f) {
        bi.ActivateBody(m_body);
        bi.AddForce(m_body, toJolt(-v * (0.5f * kAirDensity * m_settings.dragCoefficient * m_settings.frontalArea * vv)));
    }
}

void Vehicle::engineBraking()
{
    if (m_state.forwardSpeed < 3.0f)
        return;
    int down = 0; // through the tyres, so only with them on the road
    for (const JPH::Wheel* w : m_constraint->GetWheels())
        down += w->HasContact() ? 1 : 0;
    if (down < 2)
        return;
    JPH::BodyInterface& bi = m_world.bodies();
    const JPH::VehicleTransmission& t = m_controller->GetTransmission();
    const float ratio = std::abs(t.GetCurrentRatio()) * m_settings.finalDrive;
    if (t.GetCurrentGear() > 0 && t.GetClutchFriction() >= 1.0f && m_controller->GetTransmission().mClutchStrength > 0.0f && ratio > 0.0f) {
        const float rpm = m_controller->GetEngine().GetCurrentRPM();
        const float spin = std::clamp((rpm - m_settings.idleRpm) / std::max(m_settings.redlineRpm - m_settings.idleRpm, 500.0f), 0.0f, 1.0f);
        const float torque = m_baseTorque * (0.05f + 0.09f * spin);
        const float most = 0.08f * m_settings.mass * 9.81f;
        const float push = std::min(torque * ratio / std::max(m_settings.wheelRadius, 0.1f), most);
        if (std::isfinite(push) && push > 0.0f) {
            const glm::quat rot = toGlm(bi.GetRotation(m_body));
            bi.AddForce(m_body, toJolt(rot * glm::vec3(0.0f, 0.0f, -push)));
        }
    }
}

void Vehicle::drive(const DriverInput& in, float dt)
{
    m_parked = false;
    m_rollingOn = true;
    m_lastDt = std::clamp(dt, 1e-4f, 0.1f);
    JPH::BodyInterface& bi = m_world.bodies();
    const float speed = m_state.forwardSpeed;
    updateTyres(m_lastDt);
    applyScrapes();
    applyAntiRollBars();
    equaliseTandem(m_lastDt);
    levelAirRide(m_lastDt);
    moveLift(m_lastDt);
    if (m_settings.tracked) {
        driveTracked(in, m_lastDt);
        return;
    }

    // Keys are all-or-nothing, but a driver eases the wheel: turn in over
    // about a fifth of a second and centre a little quicker. Less lock at
    // speed, so a tap doesn't spin the car on the motorway.
    const float speedFactor = 1.0f / (1.0f + std::abs(speed) / 28.0f);
    const float target = std::clamp(in.steer, -1.0f, 1.0f) * speedFactor;
    const float rate = (std::abs(target) < std::abs(m_steer) || target * m_steer < 0.0f) ? 7.0f : 4.5f;
    m_steer += std::clamp(target - m_steer, -rate * dt, rate * dt);
    if (m_settings.lateralLimitG > 0.0f && std::abs(speed) > 1.0f) {
        // A turn of radius R = wheelbase / angle at speed v pulls v^2 / R: hold the angle to the limit's.
        const float most = m_settings.lateralLimitG * 9.81f * std::max(m_settings.wheelbase, 0.5f) / (speed * speed);
        const float lock = std::max(m_settings.maxSteerDegrees, 1.0f) * 3.14159265f / 180.0f;
        const float cap = std::min(std::atan(most) / lock, 1.0f);
        m_steer = std::clamp(m_steer, -cap, cap);
    }

    // One pedal for "go" and one for "stop": the brake key reverses once
    // the car has stopped, like most driving games.
    float forward = 0.0f, brake = 0.0f;
    // Launch control: both pedals floored at a standstill hold the car on its brakes with the revs up.
    const bool launch = m_settings.launchRpm > 0.0f && in.throttle > 0.5f && in.brake > 0.5f && std::abs(speed) < 0.5f &&
                        m_direction >= 0.0f && !in.handbrake;
    if (launch) {
        m_launchHeld = true;
        brake = 1.0f;
    } else if (in.throttle > 0.0f && in.brake > 0.0f) {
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
    // Engine off (not started yet, stalled, switched off): no drive forwards or backwards. The brake
    // key that would back up holds the car on its brakes instead.
    if (in.noPower && forward != 0.0f) {
        brake = std::max(brake, std::abs(forward) * (forward < 0.0f ? 1.0f : 0.0f));
        forward = 0.0f;
    }
    // The automatic shifts up by road speed, not by an engine flaring on a slipping clutch (a heavy
    // truck pulling away slips its clutch a long way; shifting on that lugs it and jerks the rig).
    {
        JPH::VehicleTransmission& t = m_controller->GetTransmission();
        const int gear = t.GetCurrentGear();
        float roadRpm = 1e9f;
        if (gear > 0 && gear <= int(t.mGearRatios.size()))
            roadRpm = std::abs(speed) / m_settings.wheelRadius * t.mGearRatios[size_t(gear - 1)] * m_settings.finalDrive * 60.0f / (2.0f * kPi);
        // Floored, an automatic holds each gear nearly to the redline (kickdown), where the engine
        // still pulls harder than it would a gear up; cruising it shifts early, at shift_up_rpm.
        const float wot = std::clamp((std::abs(forward) - 0.8f) / 0.15f, 0.0f, 1.0f);
        const float shiftUp = glm::mix(m_settings.shiftUpRpm, std::max(m_settings.shiftUpRpm, 0.96f * m_settings.redlineRpm), wot);
        t.mShiftUpRPM = roadRpm < 0.75f * shiftUp ? 1e9f : shiftUp;
        // Jolt never shifts up while a driven wheel slips more than 10%, and a strong car (or
        // traction control holding the tyres at their best slip, ~10-15%) slips that much all the
        // way through the low gears: it sat on the limiter in first. A real box shifts on its
        // output shaft's speed whatever the tyres do, so once the road says it's time, shift.
        bool driven = true;
        for (const JPH::Wheel* w : m_constraint->GetWheels())
            driven = driven && w->HasContact();
        const float engineRpm = m_controller->GetEngine().GetCurrentRPM();
        if (forward > 0.0f && driven && gear > 0 && gear < int(t.mGearRatios.size()) && !t.IsSwitchingGear() &&
            t.GetClutchFriction() >= 1.0f && engineRpm >= shiftUp && roadRpm >= 0.75f * shiftUp)
            m_upshiftWait += dt;
        else
            m_upshiftWait = 0.0f;
        if (m_upshiftWait > 0.12f) {
            t.Set(gear + 1, 0.0f);
            m_controller->GetEngine().SetCurrentRPM(std::max(m_settings.idleRpm, engineRpm * t.mGearRatios[size_t(gear)] / t.mGearRatios[size_t(gear - 1)]));
            m_upshiftWait = 0.0f;
        }
    }
    // Braking down to idle: the converter lets go (or the driver dips the clutch) before the engine
    // stalls. Left engaged, an engine that can't turn slower than idle pushes the driven wheels on
    // against the brakes, and a stop from 50 km/h came out 3 m longer just after a shift.
    // Lighter braking keeps its engine braking.
    {
        const bool stalling = brake > 0.0f && m_controller->GetEngine().GetCurrentRPM() < 1.15f * m_settings.idleRpm;
        m_controller->GetTransmission().mClutchStrength = stalling ? 0.0f : m_clutch;
    }
    float handbrake = in.handbrake ? 1.0f : 0.0f;
    if (handbrake > 0.0f && forward > 0.0f)
        forward *= 0.4f; // clutch in a bit while yanking the handbrake
    // Traction control: from the wheel loads it knows how much drive the driven tyres can put down
    // at their best slip, and asks the engine for no more torque than that (on snow or ice, much
    // less). A tyre spun far past its peak grips a quarter less and stays spun, so this keeps
    // them near the peak. (It doesn't chase each wheel's spin as well: at 60 Hz a driven wheel
    // flickers a step at a time, and cutting the throttle on those flickers only cost drive.)
    // A burnout (throttle and brake together) keeps it off.
    if (forward > 0.0f && in.brake == 0.0f && m_settings.tractionControl) {
        float hold = 0.0f; // drive force (N) the driven tyres can take at their peak
        for (const JPH::VehicleDifferentialSettings& d : m_controller->GetDifferentials())
            for (int i : {d.mLeftWheel, d.mRightWheel})
                if (i >= 0 && i < m_wheelCount && m_constraint->GetWheel(JPH::uint(i))->HasContact())
                    hold += m_gripForce[size_t(i)];
        const float ratio = std::abs(m_controller->GetTransmission().GetCurrentRatio()) * m_settings.finalDrive;
        const float full = m_controller->GetEngine().GetTorque(1.0f) * ratio / std::max(m_settings.wheelRadius, 0.1f);
        // The engine doesn't only push the car: in the low gears much of its torque goes into spinning itself
        // (and the driven wheels) up as the car gathers speed. To put `hold` down at the road while the car
        // accelerates at hold / mass, it has to make that much more: the crank's inertia seen at the road
        // through the gearing (I (ratio / r)^2, ~500 kg on a supercar in first) and the driven wheels' (I / r^2).
        // Asking for `hold` alone left the tyres at 60% of their grip in first gear.
        if (hold > 0.0f && m_settings.mass > 0.0f) {
            const float r = std::max(m_settings.wheelRadius, 0.1f);
            const float k = ratio / r;
            float spin = m_controller->GetEngine().mInertia * k * k;
            for (const JPH::VehicleDifferentialSettings& d : m_controller->GetDifferentials())
                for (int i : {d.mLeftWheel, d.mRightWheel})
                    if (i >= 0 && i < m_wheelCount)
                        spin += static_cast<const JPH::WheelSettingsWV*>(m_constraint->GetWheel(JPH::uint(i))->GetSettings())->mInertia / (r * r);
            hold *= 1.0f + spin / m_settings.mass;
        }
        if (hold > 0.0f && full > 1.0f && std::isfinite(full) && std::isfinite(hold))
            forward *= std::clamp(hold / full, 0.3f, 1.0f);
    }
    if (!launch)
        m_launchHeld = false; // the brake's off: the clutch goes in on the held revs, traction control on watch
    float governed = m_settings.governedSpeed;
    if (m_settings.snowRunner && m_settings.bareSpeed > 0.0f) {
        // (On bare ground a snowmobile is ridden gently: its track's rails melt above about 40 km/h with no snow.)
        float snow = 0.0f;
        for (const WheelSurface& w : m_surface)
            snow += std::clamp(w.snow, 0.0f, 1.0f) * 0.25f;
        const float top = governed > 0.0f ? governed : 60.0f;
        governed = glm::mix(m_settings.bareSpeed, top, snow);
        forward *= glm::mix(0.35f, 1.0f, snow); // (and gently)
    }
    if (forward > 0.0f && governed > 0.0f)
        forward *= std::clamp((governed - speed) / (3.0f / 3.6f), 0.0f, 1.0f);
    // Stability control, as every car since 2012 has: once the car slides sideways past what a
    // gripping tyre allows (a few degrees between where it points and where it goes), it brakes
    // the wheel that swings the nose back and eases the engine off. Here that wheel's yaw moment
    // goes straight onto the body, bounded by what braking one wheel on this road could give.
    // Off with the handbrake (drifts and handbrake turns are the driver's), below ~30 km/h, in
    // reverse and in the air.
    {
        const glm::quat rot = toGlm(bi.GetRotation(m_body));
        const glm::vec3 local = glm::inverse(rot) * toGlm(bi.GetLinearVelocity(m_body));
        const float beta = local.z > 1.0f ? std::atan2(local.x, local.z) : 0.0f;
        const float betaRate = (beta - m_lastBeta) / m_lastDt;
        m_lastBeta = beta;
        int down = 0;
        float road = 0.0f;
        for (int i = 0; i < 4; ++i)
            if (m_constraint->GetWheel(JPH::uint(i))->HasContact()) {
                ++down;
                road += m_surface[size_t(i)].grip;
            }
        if (m_settings.stabilityControl && handbrake == 0.0f && local.z > 8.0f && down >= 3 && !m_settings.trailer) {
            road /= float(down);
            // A tight turn at town speeds runs at a bigger angle without sliding: allow more there.
            const float allowed = glm::radians(3.5f + 8.0f * std::clamp((16.0f - local.z) / 8.0f, 0.0f, 1.0f));
            const float excess = std::abs(beta) - allowed;
            if (excess > 0.0f) {
                const float side = beta > 0.0f ? 1.0f : -1.0f;
                const float L = std::max(m_settings.wheelbase, 1.0f), W = std::max(m_settings.frontTrack, 1.0f);
                const float izz = m_settings.mass * (L * L + W * W) / 12.0f * 1.5f;
                const float growing = std::max(betaRate * side, 0.0f);
                const float want = izz * (25.0f * excess + 6.0f * growing);
                const float most = 0.3f * m_settings.mass * 9.81f * road * W;
                bi.AddTorque(m_body, toJolt(rot * glm::vec3(0.0f, side * std::min(want, most), 0.0f)));
                if (forward > 0.0f)
                    forward *= std::clamp(1.0f - excess / glm::radians(6.0f), 0.3f, 1.0f);
                m_state.stability = true;
            } else {
                m_state.stability = false;
            }
        } else {
            m_state.stability = false;
        }
    }
    // Engine braking: off the throttle in gear (or with the engine dead: a stalled one turned by the
    // wheels drags harder still), the crank's friction and pumping push back on the wheels, about a
    // tenth of its pull and more the faster it spins. Jolt's engine barely drags, so a car coasting
    // at 170 km/h with its engine off lost speed to the air alone. Not while braking: the brakes
    // checks stay the brakes'.
    if (forward == 0.0f && brake == 0.0f && handbrake == 0.0f)
        engineBraking();
    // Nobody touching anything when almost stopped: hold the car (no creeping).
    if (forward == 0.0f && brake == 0.0f && std::abs(speed) < 0.5f)
        brake = 0.3f;
    m_controller->SetDriverInput(forward, m_steer, brake, handbrake);
    if (launch) {
        // Revs held at the launch speed, clutch open, first gear in.
        JPH::VehicleTransmission& t = m_controller->GetTransmission();
        t.Set(1, 0.0f);
        JPH::VehicleEngine& e = m_controller->GetEngine();
        const float rpm = e.GetCurrentRPM();
        e.SetCurrentRPM(rpm + (std::min(m_settings.launchRpm, m_settings.redlineRpm) - rpm) * std::clamp(dt * 6.0f, 0.0f, 1.0f));
    }
    m_state.throttle = std::abs(forward);
    // Torque reaction: what the engine turns the crank with, it twists its own block (and the body
    // it's mounted in) back the other way. A longitudinal engine rolls the car (blip the throttle
    // in neutral and the driver's side lifts), a transverse one rocks it fore and aft.
    {
        const float torque = m_controller->GetEngine().GetTorque(std::abs(forward));
        m_state.engineTorque = std::isfinite(torque) ? torque : 0.0f;
        if (m_state.engineTorque > 1.0f) {
            const glm::quat rot = toGlm(bi.GetRotation(m_body));
            const glm::vec3 crank = m_settings.drive == DriveLayout::FrontWheel ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
            bi.AddTorque(m_body, toJolt(rot * crank * m_state.engineTorque));
        }
    }
    m_state.braking = brake > 0.0f && std::abs(speed) > 0.5f;
    if (forward != 0.0f || std::abs(in.steer) > 0.0f || brake > 0.0f || handbrake > 0.0f)
        bi.ActivateBody(m_body);

    // Air drag: grows with the square of speed, which is what sets top speed.
    const glm::vec3 v = toGlm(bi.GetLinearVelocity(m_body));
    const float vv = glm::length(v);
    if (vv > 1.0f) {
        const glm::vec3 drag = -v * (0.5f * kAirDensity * m_settings.dragCoefficient * m_settings.frontalArea * vv);
        bi.AddForce(m_body, toJolt(drag));
        // Downforce, split over the two axles so it presses each pair of tyres by its share.
        if (m_settings.downforceArea > 0.0f) {
            const float f = 0.5f * kAirDensity * m_settings.downforceArea * vv * vv;
            const glm::quat rot = toGlm(bi.GetRotation(m_body));
            const glm::vec3 at = toGlm(JPH::Vec3(bi.GetPosition(m_body)));
            const glm::vec3 down = rot * glm::vec3(0.0f, -1.0f, 0.0f);
            const float front = std::clamp(m_settings.downforceFront, 0.0f, 1.0f);
            for (int axle = 0; axle < 2; ++axle) {
                const float z = m_settings.axleCenter + (axle == 0 ? 0.5f : -0.5f) * m_settings.wheelbase;
                const glm::vec3 p = at + rot * glm::vec3(0.0f, 0.0f, z);
                bi.AddForce(m_body, toJolt(down * (f * (axle == 0 ? front : 1.0f - front))), JPH::RVec3(toJolt(p)));
            }
        }
    }
}

void Vehicle::driveTracked(const DriverInput& in, float dt)
{
    // Each track is a hydrostatic drive held at the speed its lever asks for: W / S run both the same way, A / D one
    // faster than the other, and on the spot one forward and one back (a pivot turn). Each side pushes the body by
    // what its track can put down (its half of the weight times the ground's grip) and the engine can give (its
    // power over the track's speed); off the levers, the tracks hold it where it stands.
    JPH::BodyInterface& bi = m_world.bodies();
    const glm::quat rot = toGlm(bi.GetRotation(m_body));
    const glm::vec3 vel = toGlm(bi.GetLinearVelocity(m_body));
    const glm::vec3 spin = glm::inverse(rot) * toGlm(bi.GetAngularVelocity(m_body));
    const float v = glm::dot(vel, rot * glm::vec3(0.0f, 0.0f, 1.0f));
    const float top = m_settings.governedSpeed > 0.0f ? m_settings.governedSpeed : 3.0f;
    const float half = 0.5f * std::max(m_settings.frontTrack, 1.0f);
    float go = std::clamp(in.throttle, 0.0f, 1.0f) - std::clamp(in.brake, 0.0f, 1.0f);
    float turn = std::clamp(in.steer, -1.0f, 1.0f);
    if (in.noPower)
        go = turn = 0.0f;
    // Steering slows the outer track's partner: about a 0.5 rad/s pivot on the spot for a typical crawler, less
    // turn the faster it goes (the steering clutch's or the pumps' share of a full lever).
    const float pivot = std::min(0.6f, 0.8f * top / half);
    const float wantV = go * top * (1.0f - 0.3f * std::abs(turn));
    const float wantW = -turn * pivot * (1.0f - 0.5f * std::abs(go));
    // (+Y turn: the left side (+X) slows, the right speeds up.)
    const float sideL = v - spin.y * half, sideR = v + spin.y * half;
    int down = 0;
    float road = 0.0f;
    for (int i = 0; i < 4; ++i)
        if (m_constraint->GetWheel(JPH::uint(i))->HasContact()) {
            ++down;
            road += m_surface[size_t(i)].grip;
        }
    road = down ? road / float(down) : 0.0f;
    const float m = m_settings.mass;
    const float grip = 0.5f * m * 9.81f * 0.75f * road * (float(down) / 4.0f);
    const float power = m_settings.engineTorque * m_settings.redlineRpm * 2.0f * kPi / 60.0f * 0.5f; // (W, a side: about the rated power's half)
    // Both tracks together toward the speed asked for, and one against the other toward the turn asked for (held
    // harder: the tracks' ends skid sideways as it slews, which takes most of what they can push).
    const float together = m * 6.0f * (wantV - v);
    const float apart = m * 20.0f * (wantW - spin.y) * half;
    auto side = [&](float f, float now) {
        const float most = std::min(grip, power / std::max(std::abs(now), 0.5f));
        return std::clamp(f, -most, most);
    };
    const float fL = side(0.5f * (together - apart), sideL), fR = side(0.5f * (together + apart), sideR);
    const glm::vec3 at = toGlm(JPH::Vec3(bi.GetPosition(m_body)));
    const glm::vec3 fwd = rot * glm::vec3(0.0f, 0.0f, 1.0f);
    const float y = std::max(m_settings.wheelRadius, 0.2f);
    bi.AddForce(m_body, toJolt(fwd * fL), JPH::RVec3(toJolt(at + rot * glm::vec3(half, y, m_settings.axleCenter))));
    bi.AddForce(m_body, toJolt(fwd * fR), JPH::RVec3(toJolt(at + rot * glm::vec3(-half, y, m_settings.axleCenter))));
    // The wheels roll free (the tracks do the pushing), and stand on their brakes once it's still and nobody asks.
    const bool still = std::abs(v) < 0.25f && std::abs(spin.y) < 0.08f && go == 0.0f && turn == 0.0f;
    m_controller->GetTransmission().mClutchStrength = 0.0f;
    m_controller->SetDriverInput(0.0f, 0.0f, still ? 1.0f : 0.0f, 0.0f);
    // The engine's note: it revs with the levers.
    const float effort = std::clamp(std::max(std::abs(go), std::abs(turn)), 0.0f, 1.0f);
    JPH::VehicleEngine& e = m_controller->GetEngine();
    const float rpm = m_settings.idleRpm + (m_settings.redlineRpm * 0.85f - m_settings.idleRpm) * effort;
    e.SetCurrentRPM(e.GetCurrentRPM() + (rpm - e.GetCurrentRPM()) * std::clamp(dt * 3.0f, 0.0f, 1.0f));
    m_state.throttle = effort;
    m_state.engineTorque = m_settings.engineTorque * effort;
    m_state.braking = false;
    m_state.stability = false;
    m_steer = turn;
    m_trackTurn = turn != 0.0f;
    if (effort > 0.0f)
        bi.ActivateBody(m_body);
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
    const float stepDt = std::max(m_lastDt, 1e-4f);
    for (int i = 0; i < m_wheelCount; ++i) {
        const JPH::Wheel* w = m_constraint->GetWheel(JPH::uint(i));
        const auto* wv = static_cast<const JPH::WheelWV*>(w);
        WheelState& ws = m_wheels[size_t(i)];
        ws.used = true;
        ws.dual = m_dual[size_t(i)];
        ws.innerTyre = m_inner[size_t(i)];
        m_load[size_t(i)] = w->HasContact() ? std::max(w->GetSuspensionLambda() / stepDt, 0.0f) : 0.0f;
        ws.load = m_load[size_t(i)];
        const JPH::RMat44 t = m_constraint->GetWheelWorldTransform(JPH::uint(i), JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
        ws.position = toGlm(JPH::Vec3(t.GetTranslation()));
        ws.steerAngle = w->GetSteerAngle();
        ws.steering = body * m_wheelTilt[size_t(i)] * glm::angleAxis(ws.steerAngle, glm::vec3(0, 1, 0));
        ws.detached = m_detached[size_t(i)];
        ws.tyre = m_tyres[size_t(i)];
        ws.radius = w->GetSettings()->mRadius;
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
