#include "CupDice.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>

namespace deck {
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
// Built big and slowed to match, as in TableDice.cpp: real dice are smaller than the
// slack Jolt allows between touching bodies.
constexpr float kScale = 25.0f;
constexpr float kTick = 1.0f / 240.0f;
constexpr JPH::ObjectLayer kStill = 0, kMoving = 1;

constexpr float kDrop = 0.10f;                    // how high the cup is when the dice are let go in it
constexpr float kDownAt = 0.10f;                  // seconds from there to the mat
constexpr float kPushFrom = 0.40f, kPush = 0.55f; // when the three pushes start, and how long each takes
constexpr float kPushReach = 0.055f;              // metres
constexpr float kPushed = kPushFrom + 3.0f * kPush, kRested = kPushed + 0.35f;
constexpr float kLift = 0.40f;

class Broad final : public JPH::BroadPhaseLayerInterface {
public:
    unsigned GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override
    {
        return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(l));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Mat"; }
#endif
};
class VsBroad final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override
    {
        return a == kMoving || b != JPH::BroadPhaseLayer(0);
    }
};
class Pairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return a == kMoving || b == kMoving; }
};
struct Init {
    Init() { redline::physics::initializePhysics(); }
};
enum Tag : uint64_t { TagMat = 1, TagCup, TagDie = 16 };

glm::quat anyTurn(Rng& rng)
{
    const float a = rng.unit(), b = rng.unit() * kTau, c = rng.unit() * kTau;
    return glm::normalize(glm::quat(std::sqrt(a) * std::cos(c), std::sqrt(1.0f - a) * std::sin(b),
                                    std::sqrt(1.0f - a) * std::cos(b), std::sqrt(a) * std::sin(c)));
}
// Where the cup is, t seconds after the dice are let go in it.
glm::vec3 cupAt(float t)
{
    if (t < kDownAt)
        return {0.0f, kDrop * (1.0f - t / kDownAt), 0.0f};
    if (t < kPushFrom || t > kPushed)
        return glm::vec3(0.0f);
    return {0.0f, 0.0f, -kPushReach * std::sin((t - kPushFrom) / kPush * kTau)}; // away, back, and home
}
} // namespace

struct CupDice::World : Init, JPH::ContactListener {
    Broad broad;
    VsBroad vsBroad;
    Pairs pairs;
    JPH::TempAllocatorMalloc temp;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    JPH::BodyID mat, cup;
    std::array<JPH::BodyID, 2> die;
    std::vector<Knock> knocks;

    World()
    {
        system.Init(16, 0, 256, 256, broad, vsBroad, pairs);
        system.SetContactListener(this);
        // Cotton stretched over a quilted bed: soft, and it grips.
        JPH::BodyCreationSettings s(new JPH::BoxShape(JPH::Vec3(1.8f, 0.05f, 0.3f) * kScale), JPH::RVec3(0.0f, -0.05f * kScale, 0.0f),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, kStill);
        s.mRestitution = 0.22f;
        s.mFriction = 0.45f;
        s.mUserData = TagMat;
        mat = bodies().CreateAndAddBody(s, JPH::EActivation::DontActivate);

        // The cup: a ring of leaning staves under a flat crown, as thick outward as they need to be.
        constexpr int staves = 20;
        constexpr float thick = 0.008f;
        const float lean = std::atan2(kMouth - kCrown, kHeight), slant = std::hypot(kMouth - kCrown, kHeight);
        JPH::StaticCompoundShapeSettings shape;
        for (int i = 0; i < staves; ++i) {
            const glm::quat turn = glm::angleAxis(kTau * float(i) / float(staves), glm::vec3(0, 1, 0)) *
                                   glm::angleAxis(lean, glm::vec3(0, 0, 1)); // its top leans in over the middle
            const float r = (kMouth + kCrown) * 0.5f;
            const glm::vec3 middle = glm::angleAxis(kTau * float(i) / float(staves), glm::vec3(0, 1, 0)) * glm::vec3(r, kHeight * 0.5f, 0.0f) +
                                     turn * glm::vec3(thick, 0.0f, 0.0f);
            const float half = (kMouth + thick) * std::tan(kPi / float(staves));
            shape.AddShape(toJolt(middle * kScale), toJolt(turn),
                           new JPH::BoxShape(JPH::Vec3(thick, slant * 0.5f, half) * kScale, 0.01f));
        }
        shape.AddShape(JPH::Vec3(0.0f, (kHeight + thick) * kScale, 0.0f), JPH::Quat::sIdentity(),
                       new JPH::BoxShape(JPH::Vec3(kMouth, thick, kMouth) * kScale, 0.01f));
        JPH::BodyCreationSettings c(shape.Create().Get(), JPH::RVec3(0.0f, 0.5f * kScale, 0.0f), JPH::Quat::sIdentity(),
                                    JPH::EMotionType::Kinematic, kMoving);
        c.mRestitution = 0.25f;
        c.mFriction = 0.3f;
        c.mUserData = TagCup;
        cup = bodies().CreateAndAddBody(c, JPH::EActivation::Activate);
        system.OptimizeBroadPhase();
    }
    ~World()
    {
        for (JPH::BodyID id : {mat, cup, die[0], die[1]})
            destroy(id);
    }
    JPH::BodyInterface& bodies() { return system.GetBodyInterface(); }
    void destroy(JPH::BodyID id)
    {
        if (id.IsInvalid())
            return;
        bodies().RemoveBody(id);
        bodies().DestroyBody(id);
    }
    void putCup(const glm::vec3& p) { bodies().SetPositionAndRotation(cup, JPH::RVec3(toJolt(p * kScale)), JPH::Quat::sIdentity(), JPH::EActivation::Activate); }
    void moveCup(const glm::vec3& p, const glm::quat& turn = glm::quat(1, 0, 0, 0)) { bodies().MoveKinematic(cup, JPH::RVec3(toJolt(p * kScale)), toJolt(turn), kTick); }
    Placed placed(JPH::BodyID id)
    {
        const JPH::RVec3 p = bodies().GetPosition(id);
        return {glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ())) / kScale, glm::normalize(toGlm(bodies().GetRotation(id)))};
    }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& mf, JPH::ContactSettings&) override
    {
        const JPH::RVec3 at = mf.GetWorldSpaceContactPointOn1(0);
        const float v = std::abs((a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(mf.mWorldSpaceNormal)) / kScale;
        if (v < 0.05f || knocks.size() >= 48)
            return;
        const uint64_t other = std::min(a.GetUserData(), b.GetUserData());
        knocks.push_back({other >= TagDie ? Knock::On::Die : other == TagCup ? Knock::On::Cup : Knock::On::Mat, v,
                          glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())) / kScale});
    }
};

CupDice::CupDice() : m(std::make_unique<World>())
{
    m_cup.position = {0.16f, 0.0f, 0.10f}; // set aside, the dice on the cloth
    m_dice[0].position = {-0.012f, kSize * 0.5f, 0.0f};
    m_dice[1].position = {0.012f, kSize * 0.5f, 0.0f};
}
CupDice::~CupDice() = default;

void CupDice::shake(Rng& rng)
{
    for (size_t d = 0; d < 2; ++d) {
        m->destroy(m->die[d]);
        const float h = kSize * 0.5f * kScale;
        const glm::vec3 from((float(d) - 0.5f) * 0.030f, kDrop + 0.018f, rng.range(-0.004f, 0.004f));
        JPH::BodyCreationSettings s(new JPH::BoxShape(JPH::Vec3::sReplicate(h), h * 0.14f), JPH::RVec3(toJolt(from * kScale)),
                                    toJolt(anyTurn(rng)), JPH::EMotionType::Dynamic, kMoving);
        s.mMotionQuality = JPH::EMotionQuality::LinearCast;
        s.mRestitution = 0.3f;
        s.mFriction = 0.4f;
        s.mMaxLinearVelocity = 1000.0f;
        s.mMaxAngularVelocity = 400.0f;
        s.mAllowSleeping = false;
        s.mLinearVelocity = toJolt(glm::vec3(rng.range(-0.4f, 0.4f), rng.range(-0.6f, 0.2f), rng.range(-0.4f, 0.4f)) * kScale);
        s.mAngularVelocity = JPH::Vec3(rng.range(-45.0f, 45.0f), rng.range(-45.0f, 45.0f), rng.range(-45.0f, 45.0f));
        s.mUserData = TagDie + uint64_t(d);
        m->die[d] = m->bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    }
    m->putCup(cupAt(0.0f));
    m->knocks.clear();
    m_phase = Phase::Shake;
    m_time = m_still = m_left = 0.0f;
    m_counts = false;
    m_shifts = 0;
    m_known = {0, 0};
}

void CupDice::open()
{
    if (m_phase != Phase::Covered)
        return;
    m_phase = Phase::Lifting;
    m_time = m_still = 0.0f;
}

void CupDice::read()
{
    m_counts = true;
    for (size_t d = 0; d < 2; ++d) {
        m_dice[d] = m->placed(m->die[d]);
        float best = -2.0f;
        for (int n = 1; n <= 6; ++n)
            if (const float up = (m_dice[d].rotation * TableDice::faceNormal(n)).y; up > best) {
                best = up;
                m_faces[d] = n;
            }
        const float y = m_dice[d].position.y;
        const bool flat = best > 0.985f && y > 0.0f && y < kSize * 0.62f;
        m_counts = m_counts && flat;
        if (flat && m_phase == Phase::Covered) {
            m_shifts += m_known[d] && m_known[d] != m_faces[d];
            m_known[d] = m_faces[d];
        }
    }
}

void CupDice::step(float dt, const glm::vec3& gravity, const glm::vec3& tremor)
{
    if (m_phase == Phase::Idle)
        return;
    // Shaking the cup, before it comes down: a swing of the arm, with the dice in it.
    if (diceInHand()) {
        const float t = m_time / kInAir, swing = std::sin(t * kTau * 3.0f) * (1.0f - t);
        m_cup.position = {0.05f * swing, kDrop + 0.14f * std::sin(t * kPi), 0.10f * (1.0f - t)};
        m_cup.rotation = glm::angleAxis(kPi * glm::smoothstep(1.0f, 0.75f, t), glm::vec3(1, 0, 0)); // mouth up, then over
        m_time += dt;
        return;
    }
    // On a mat that is itself being thrown about, things fall the other way.
    m->system.SetGravity(toJolt((gravity - tremor) * kScale));
    const bool falling = m_phase == Phase::Shake;
    for (m_left += dt; m_left >= kTick; m_left -= kTick) {
        m_time += kTick;
        if (falling) {
            const float t = m_time - kInAir;
            m->moveCup(cupAt(t));
            if (m_needles && t > kPushFrom && t < kPushed && std::fmod(t - kPushFrom, 0.08f) < kTick)
                for (size_t d = 0; d < 2; ++d) {
                    const Placed p = m->placed(m->die[d]);
                    const float speed = m->bodies().GetLinearVelocity(m->die[d]).Length() / kScale;
                    for (int n : {1, 3, 5})
                        if (speed > 0.05f && (p.rotation * TableDice::faceNormal(n)).y < -0.985f && m->knocks.size() < 48)
                            m->knocks.push_back({Knock::On::Needle, speed, p.position});
                }
        } else if (m_phase == Phase::Lifting) {
            // Straight up, clear of the dice, then back to the thrower's side.
            const float t = std::min(m_time / kLift, 1.0f), away = glm::smoothstep(0.4f, 1.0f, t);
            m->moveCup({0.12f * away, 0.16f * glm::smoothstep(0.0f, 0.7f, t), 0.12f * away}, glm::angleAxis(0.7f * away, glm::vec3(-1, 0, 0)));
        } else if (m_phase == Phase::Covered)
            m->moveCup(glm::vec3(0.0f));
        m->system.Update(kTick, 1, &m->temp, &m->jobs);
        bool still = true;
        for (JPH::BodyID id : m->die)
            still = still && m->bodies().GetLinearVelocity(id).Length() / kScale < 0.012f &&
                    m->bodies().GetAngularVelocity(id).Length() < 0.5f;
        m_still = still ? m_still + kTick : 0.0f;
    }
    m_cup = m->placed(m->cup);
    if (falling && m_time - kInAir > kRested && (m_still > 0.1f || m_time - kInAir > kRested + 2.0f))
        m_phase = Phase::Covered;
    read();
    // The cup only counts as off once nothing is still toppling out of it.
    if (m_phase == Phase::Lifting && m_time > kLift && (m_still > 0.15f || m_time > 4.0f))
        m_phase = Phase::Open;
}

std::vector<CupDice::Knock> CupDice::takeKnocks() { return std::exchange(m->knocks, {}); }

// --- The train ---

namespace {
constexpr float kCars = 8.0f, kCar = 20.0f, kSpeed = 12.5f;
constexpr float kAxles[] = {2.0f, 4.1f, 15.9f, 18.0f}; // metres from the front of each car
constexpr float kRing = 0.075f;                         // how fast each thump dies away, seconds
} // namespace

float trainLasts() { return kCars * kCar / kSpeed + 4.0f * kRing; }

glm::vec3 trainShake(float seconds, float strength)
{
    glm::vec3 a(0.0f);
    if (seconds < 0.0f || seconds > trainLasts())
        return a;
    const float gone = seconds * kSpeed;
    const int car = int(gone / kCar);
    for (int c = std::max(0, car - 1); c <= car && c < int(kCars); ++c)
        for (float axle : kAxles) {
            const float since = (gone - float(c) * kCar - axle) / kSpeed;
            if (since < 0.0f || since > 6.0f * kRing)
                continue;
            const float ring = std::exp(-since / kRing);
            a.y += ring * std::sin(kTau * 13.0f * since);
            a.x += 0.45f * ring * std::sin(kTau * 7.0f * since);
            a.z += 0.30f * ring * std::sin(kTau * 9.0f * since + 0.6f * float(c));
        }
    return a * (55.0f * strength);
}

} // namespace deck
