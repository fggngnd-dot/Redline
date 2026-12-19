#include "dice/DicePhysics.h"

#include "Random.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::dice {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kScale = 25.0f;      // the dice world is this many times life size
constexpr float kTick = 1.0f / 240.0f;
constexpr float kHalf = kDieSize * 0.5f;
constexpr float kGiveUp = 7.0f;      // seconds: something's wrong, call it no roll
// How far a crooked die's weight sits from its middle, as a share of half its width.
constexpr float kLoadOffset = 0.6f;

enum Tag : uint64_t { TagGround = 1, TagWall, TagRoad, TagShoe, TagDie0 = 16, TagDie1 };

constexpr JPH::ObjectLayer kStill = 0, kMoving = 1;

class Broad final : public JPH::BroadPhaseLayerInterface {
public:
    unsigned GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override
    {
        return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(l));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Dice"; }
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

} // namespace

struct DicePhysics::World final : public JPH::ContactListener {
    Broad broad;
    VsBroad vsBroad;
    Pairs pairs;
    JPH::TempAllocatorMalloc temp;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    std::vector<JPH::BodyID> still;
    std::array<JPH::BodyID, 2> die;
    std::array<bool, 2> reachedWall{false, false};
    std::vector<Knock> knocks;

    World()
    {
        system.Init(64, 0, 256, 256, broad, vsBroad, pairs);
        system.SetGravity(JPH::Vec3(0.0f, -9.81f * kScale, 0.0f));
        system.SetContactListener(this);
    }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override
    {
        const uint64_t ta = a.GetUserData(), tb = b.GetUserData();
        for (int d = 0; d < 2; ++d)
            if ((ta == TagDie0 + uint64_t(d) && tb == TagWall) || (tb == TagDie0 + uint64_t(d) && ta == TagWall))
                reachedWall[size_t(d)] = true;
        const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        const JPH::Vec3 v = a.GetPointVelocity(at) - b.GetPointVelocity(at);
        const float into = std::abs(v.Dot(m.mWorldSpaceNormal)) / kScale;
        if (into < 0.12f || knocks.size() >= 64)
            return;
        const uint64_t other = ta >= TagDie0 ? tb : ta;
        Knock k;
        k.on = other >= TagDie0 ? Knock::On::Die : other == TagWall ? Knock::On::Wall : other == TagShoe ? Knock::On::Shoe : Knock::On::Ground;
        k.position = glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())) / kScale;
        k.speed = into;
        knocks.push_back(k);
    }
};

DicePhysics::DicePhysics() = default;

DicePhysics::~DicePhysics()
{
    if (m_world)
        clearBodies();
}

void DicePhysics::clearBodies()
{
    JPH::BodyInterface& bi = m_world->system.GetBodyInterface();
    auto drop = [&](JPH::BodyID& id) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
        id = JPH::BodyID();
    };
    for (JPH::BodyID& id : m_world->still)
        drop(id);
    m_world->still.clear();
    for (JPH::BodyID& id : m_world->die)
        drop(id);
}

glm::vec3 faceNormal(int n)
{
    switch (n) {
    case 1: return {0, 1, 0};
    case 6: return {0, -1, 0};
    case 2: return {0, 0, 1};
    case 5: return {0, 0, -1};
    case 3: return {1, 0, 0};
    default: return {-1, 0, 0};
    }
}

int faceUp(const glm::quat& rotation, float* square)
{
    int best = 1;
    float y = -2.0f;
    for (int n = 1; n <= 6; ++n) {
        const float up = (rotation * faceNormal(n)).y;
        if (up > y) {
            y = up;
            best = n;
        }
    }
    if (square)
        *square = y;
    return best;
}

ThrowSpec handThrow(Random& rng, const glm::vec3& hand, float power, float aim)
{
    ThrowSpec t;
    power = std::clamp(power, 0.0f, 1.0f);
    const float forward = 1.3f + 3.4f * power;
    const float up = 0.15f + 0.35f * power;
    for (int d = 0; d < 2; ++d) {
        DieState& s = t.from[size_t(d)];
        s.position = hand + glm::vec3((float(d) - 0.5f) * kDieSize * 1.9f, rng.range(-0.004f, 0.004f), rng.range(-0.006f, 0.006f));
        // Shaken in a closed fist: any way up (a uniformly random turn).
        const float u1 = rng.unit(), u2 = rng.unit() * 6.2831853f, u3 = rng.unit() * 6.2831853f;
        s.rotation = glm::normalize(glm::quat(std::sqrt(u1) * std::cos(u3), std::sqrt(1.0f - u1) * std::sin(u2),
                                              std::sqrt(1.0f - u1) * std::cos(u2), std::sqrt(u1) * std::sin(u3)));
        t.velocity[size_t(d)] = {aim * 0.7f + rng.range(-0.22f, 0.22f), up + rng.range(-0.15f, 0.15f),
                                 -forward * rng.range(0.92f, 1.08f)};
        t.spin[size_t(d)] = {-rng.range(10.0f, 60.0f) * (0.5f + power), rng.range(-30.0f, 30.0f), rng.range(-30.0f, 30.0f)};
    }
    return t;
}

void DicePhysics::throwDice(const Pit& pit, const ThrowSpec& spec)
{
    if (!m_world) {
        redline::physics::initializePhysics();
        m_world = std::make_unique<World>();
    }
    clearBodies();
    JPH::BodyInterface& bi = m_world->system.GetBodyInterface();
    auto box = [&](const glm::vec3& centre, const glm::vec3& half, float yaw, uint64_t tag, float bounce, float friction) {
        const glm::vec3 h = half * kScale;
        const float round = std::min(0.05f, std::min(h.x, std::min(h.y, h.z)) * 0.5f);
        JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(h), round), JPH::RVec3(toJolt(centre * kScale)),
                                    toJolt(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), JPH::EMotionType::Static, kStill);
        s.mRestitution = bounce;
        s.mFriction = friction;
        s.mUserData = tag;
        m_world->still.push_back(bi.CreateAndAddBody(s, JPH::EActivation::DontActivate));
    };
    const float w = pit.halfWidth + 3.0f;
    // Concrete pavement to the kerb, the road below it, and a masonry wall.
    box({0.0f, -0.5f, (pit.kerb - 1.0f) * 0.5f}, {w, 0.5f, (pit.kerb + 1.0f) * 0.5f}, 0.0f, TagGround, 0.46f, 0.45f);
    box({0.0f, -0.5f - pit.kerbDrop, pit.kerb + 4.0f}, {w, 0.5f, 4.0f}, 0.0f, TagRoad, 0.3f, 0.6f);
    box({0.0f, 1.5f, -0.5f}, {w, 2.0f, 0.5f}, 0.0f, TagWall, 0.5f, 0.4f);
    for (const Pit::Box& b : pit.boxes)
        box(b.centre, b.half, b.yaw, TagShoe, 0.2f, 0.6f);

    for (int d = 0; d < 2; ++d) {
        const float h = kHalf * kScale;
        JPH::Ref<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3::sReplicate(h), h * 0.22f); // rounded corners
        if (const int load = spec.load[size_t(d)]; load >= 1 && load <= 6) // heavy on the opposite side
            shape = new JPH::OffsetCenterOfMassShape(shape, toJolt(faceNormal(7 - load) * (h * kLoadOffset)));
        const DieState& from = spec.from[size_t(d)];
        JPH::BodyCreationSettings s(shape, JPH::RVec3(toJolt(from.position * kScale)), toJolt(from.rotation), JPH::EMotionType::Dynamic,
                                    kMoving);
        s.mMotionQuality = JPH::EMotionQuality::LinearCast;
        s.mRestitution = 0.3f;
        s.mFriction = 0.35f;
        s.mLinearDamping = 0.02f;
        s.mAngularDamping = 0.05f;
        s.mMaxLinearVelocity = 1000.0f;
        s.mMaxAngularVelocity = 400.0f;
        s.mAllowSleeping = false;
        s.mLinearVelocity = toJolt(spec.velocity[size_t(d)] * kScale);
        s.mAngularVelocity = toJolt(spec.spin[size_t(d)]);
        s.mUserData = TagDie0 + uint64_t(d);
        m_world->die[size_t(d)] = bi.CreateAndAddBody(s, JPH::EActivation::Activate);
    }
    m_world->reachedWall = {false, false};
    m_world->knocks.clear();
    m_world->system.OptimizeBroadPhase();
    m_dice = spec.from;
    m_pitKerb = pit.kerb;
    m_result = {};
    m_rolling = true;
    m_time = m_still = 0.0f;
}

bool DicePhysics::step(float dt)
{
    if (!m_rolling)
        return false;
    JPH::BodyInterface& bi = m_world->system.GetBodyInterface();
    const int ticks = std::max(1, int(std::lround(dt / kTick)));
    for (int i = 0; i < ticks && m_rolling; ++i) {
        m_world->system.Update(kTick, 1, &m_world->temp, &m_world->jobs);
        m_time += kTick;
        bool still = true;
        for (int d = 0; d < 2; ++d) {
            const JPH::BodyID id = m_world->die[size_t(d)];
            still = still && bi.GetLinearVelocity(id).Length() / kScale < 0.012f && bi.GetAngularVelocity(id).Length() < 0.6f;
        }
        m_still = still ? m_still + kTick : 0.0f;
        if (m_still > 0.22f || m_time > kGiveUp)
            m_rolling = false;
    }
    for (int d = 0; d < 2; ++d) {
        // (GetPosition is the shape's middle, whatever its centre of mass.)
        const JPH::RVec3 p = bi.GetPosition(m_world->die[size_t(d)]);
        m_dice[size_t(d)].position = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ())) / kScale;
        m_dice[size_t(d)].rotation = glm::normalize(toGlm(bi.GetRotation(m_world->die[size_t(d)])));
    }
    if (!m_rolling)
        finish();
    return m_rolling;
}

void DicePhysics::finish()
{
    using Why = ThrowResult::Why;
    m_result = {};
    m_result.settled = true;
    bool cocked = false, off = false;
    for (int d = 0; d < 2; ++d) {
        const DieState& s = m_dice[size_t(d)];
        float square = 0.0f;
        m_result.faces[size_t(d)] = faceUp(s.rotation, &square);
        if (s.position.y < -0.02f || s.position.z > m_pitKerb)
            off = true;
        else if (square < 0.985f || s.position.y > kHalf + 0.002f) // leaning on something, or up on a shoe or the other die
            cocked = true;
    }
    m_result.why = off ? Why::OffKerb : m_time > kGiveUp ? Why::Lost : cocked ? Why::Cocked
                 : !(m_world->reachedWall[0] || m_world->reachedWall[1]) ? Why::Short : Why::Good;
    m_result.counts = m_result.why == Why::Good;
}

std::vector<Knock> DicePhysics::takeKnocks()
{
    std::vector<Knock> out;
    if (m_world)
        out.swap(m_world->knocks);
    return out;
}

} // namespace sandbox::dice
