#include "TableDice.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>

#include <algorithm>
#include <fstream>

namespace deck {
using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {
constexpr float kScale = 25.0f;
constexpr float kTick = 1.0f / 240.0f;
constexpr JPH::ObjectLayer kStill = 0, kMoving = 1;

class Broad final : public JPH::BroadPhaseLayerInterface {
public:
    unsigned GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override
    {
        return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(l));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Table"; }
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

// One little world, its fixed parts and its gravity.
struct Small {
    Broad broad;
    VsBroad vsBroad;
    Pairs pairs;
    JPH::TempAllocatorMalloc temp;
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    std::vector<JPH::BodyID> fixed;

    explicit Small(unsigned bodies)
    {
        system.Init(bodies, 0, bodies * 16, bodies * 16, broad, vsBroad, pairs);
        setGravity({0.0f, -kG, 0.0f});
    }
    ~Small()
    {
        for (JPH::BodyID id : fixed)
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
    void setGravity(const glm::vec3& g) { system.SetGravity(toJolt(g * kScale)); }
    JPH::BodyID box(const glm::vec3& centre, const glm::vec3& half, uint64_t tag, float bounce, float friction,
                    bool moves = false, const glm::quat& turn = glm::quat(1, 0, 0, 0))
    {
        const glm::vec3 h = half * kScale;
        const float round = std::min(0.02f, std::min({h.x, h.y, h.z}) * 0.4f);
        JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(h), round), JPH::RVec3(toJolt(centre * kScale)), toJolt(turn),
                                    moves ? JPH::EMotionType::Kinematic : JPH::EMotionType::Static, moves ? kMoving : kStill);
        s.mRestitution = bounce;
        s.mFriction = friction;
        s.mUserData = tag;
        const JPH::BodyID id = bodies().CreateAndAddBody(s, moves ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
        fixed.push_back(id);
        return id;
    }
    Placed placed(JPH::BodyID id)
    {
        const JPH::RVec3 p = bodies().GetPosition(id);
        return {glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ())) / kScale,
                glm::normalize(toGlm(bodies().GetRotation(id)))};
    }
};

// Shaken in a closed hand: a uniformly random way up.
glm::quat anyTurn(Rng& rng)
{
    const float a = rng.unit(), b = rng.unit() * kTau, c = rng.unit() * kTau;
    return glm::normalize(glm::quat(std::sqrt(a) * std::cos(c), std::sqrt(1.0f - a) * std::sin(b),
                                    std::sqrt(1.0f - a) * std::cos(b), std::sqrt(a) * std::sin(c)));
}
enum Tag : uint64_t { TagFelt = 1, TagWall, TagShelf, TagDie = 16 };

float hitSpeed(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m)
{
    const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
    return std::abs((a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal)) / kScale;
}
} // namespace

// --- Dice ---

struct TableDice::World : Init, Small, JPH::ContactListener {
    std::array<JPH::BodyID, 2> die;
    std::vector<Knock> knocks;

    World() : Small(512)
    {
        system.SetContactListener(this);
        const float L = kHalfLength, W = kHalfWidth, H = kWall;
        // Felt over a sprung wooden bed, rubber walls. The ends are studded with
        // pyramids: rows of slanted blocks that scatter the dice stand in for them.
        box({0, -0.25f, 0}, {L + 0.4f, 0.25f, W + 0.4f}, TagFelt, 0.32f, 0.42f);
        for (float s : {-1.0f, 1.0f}) {
            box({0, H * 0.5f, s * (W + 0.1f)}, {L + 0.4f, H * 1.5f, 0.1f}, TagWall, 0.45f, 0.5f);
            box({s * (L + 0.1f), H * 0.5f, 0}, {0.1f, H * 1.5f, W + 0.4f}, TagWall, 0.5f, 0.6f);
            for (int row = 0; row < 4; ++row)
                for (int i = -12; i <= 12; ++i) {
                    const float way = (i + row) % 2 ? 1.0f : -1.0f;
                    const glm::quat turn = glm::angleAxis(kPi * 0.25f, glm::normalize(glm::vec3(0.0f, 1.0f, way)));
                    box({s * (L + 0.004f), 0.012f + 0.03f * float(row), float(i) * 0.05f + (row % 2 ? 0.025f : 0.0f)},
                        glm::vec3(0.011f), TagWall, 0.5f, 0.6f, false, turn);
                }
        }
        system.OptimizeBroadPhase();
    }
    ~World()
    {
        for (JPH::BodyID id : die)
            destroy(id);
    }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override
    {
        const float v = hitSpeed(a, b, m);
        if (v < 0.12f || knocks.size() >= 48)
            return;
        const uint64_t other = std::min(a.GetUserData(), b.GetUserData());
        const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        knocks.push_back({other >= TagDie ? Knock::On::Die : other == TagWall ? Knock::On::Wall : Knock::On::Felt, v,
                          glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ())) / kScale});
    }
};

TableDice::TableDice() : m(std::make_unique<World>())
{
    m_dice[0].position = {-1.2f, kSize * 0.5f, 0.10f};
    m_dice[1].position = {-1.2f, kSize * 0.5f, 0.13f};
}
TableDice::~TableDice() = default;

glm::vec3 TableDice::faceNormal(int n)
{
    static const glm::vec3 normals[] = {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 0, -1}, {0, -1, 0}};
    return normals[n - 1];
}

void TableDice::roll(Rng& rng, float power, float aim, const glm::vec3& gravity)
{
    m->setGravity(gravity);
    power = std::clamp(power, 0.0f, 1.0f);
    for (int d = 0; d < 2; ++d) {
        m->destroy(m->die[size_t(d)]);
        const float h = kSize * 0.5f * kScale;
        const glm::vec3 from(-1.45f, 0.22f, (float(d) - 0.5f) * 0.034f + rng.range(-0.004f, 0.004f));
        // Razor-edged casino dice: hardly rounded at all.
        JPH::BodyCreationSettings s(new JPH::BoxShape(JPH::Vec3::sReplicate(h), h * 0.10f), JPH::RVec3(toJolt(from * kScale)),
                                    toJolt(anyTurn(rng)), JPH::EMotionType::Dynamic, kMoving);
        s.mMotionQuality = JPH::EMotionQuality::LinearCast;
        s.mRestitution = 0.35f;
        s.mFriction = 0.35f;
        s.mMaxLinearVelocity = 1000.0f;
        s.mMaxAngularVelocity = 400.0f;
        s.mAllowSleeping = false;
        const glm::vec3 v((2.4f + 3.6f * power) * rng.range(0.94f, 1.06f), 0.5f + rng.range(-0.2f, 0.3f),
                          aim * 0.7f + rng.range(-0.18f, 0.18f));
        s.mLinearVelocity = toJolt(v * kScale);
        s.mAngularVelocity = JPH::Vec3(rng.range(-25.0f, 25.0f), rng.range(-25.0f, 25.0f), -rng.range(15.0f, 55.0f));
        s.mUserData = TagDie + uint64_t(d);
        m->die[size_t(d)] = m->bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    }
    m->knocks.clear();
    m_rolling = true;
    m_counts = false;
    m_time = m_still = m_left = 0.0f;
}

bool TableDice::step(float dt, const glm::vec3& gravity)
{
    if (!m_rolling)
        return false;
    m->setGravity(gravity);
    for (m_left += dt; m_left >= kTick && m_rolling; m_left -= kTick) {
        m->system.Update(kTick, 1, &m->temp, &m->jobs);
        m_time += kTick;
        bool still = true;
        for (JPH::BodyID id : m->die)
            still = still && m->bodies().GetLinearVelocity(id).Length() / kScale < 0.012f &&
                    m->bodies().GetAngularVelocity(id).Length() < 0.5f;
        m_still = still ? m_still + kTick : 0.0f;
        m_rolling = m_still < 0.2f && m_time < 9.0f;
    }
    m_counts = !m_rolling;
    for (size_t d = 0; d < 2; ++d) {
        m_dice[d] = m->placed(m->die[d]);
        float best = -2.0f;
        for (int n = 1; n <= 6; ++n)
            if (const float up = (m_dice[d].rotation * faceNormal(n)).y; up > best) {
                best = up;
                m_faces[d] = n;
            }
        const float y = m_dice[d].position.y;
        m_counts = m_counts && best > 0.985f && y > 0.0f && y < kSize * 0.62f;
    }
    return m_rolling;
}

std::vector<TableDice::Knock> TableDice::takeKnocks() { return std::exchange(m->knocks, {}); }

// --- Coins ---

struct CoinPusher::World : Init, Small, JPH::ContactListener {
    std::vector<JPH::BodyID> coins;
    JPH::BodyID shelf;
    JPH::Ref<JPH::Shape> coin;
    int clinks = 0;

    World() : Small(512)
    {
        system.SetContactListener(this);
        coin = new JPH::CylinderShape(kCoinThick * 0.5f * kScale, kCoinR * kScale, 0.008f);
        const float W = kHalfWidth;
        // Polished steel: coins slide easily on it and on each other.
        box({0, -0.05f, (kBedBack + kEdge) * 0.5f}, {W, 0.05f, (kEdge - kBedBack) * 0.5f}, TagFelt, 0.1f, 0.16f);
        for (float s : {-1.0f, 1.0f})
            box({s * (W + 0.02f), 0.2f, (kBedBack + kGutterFrom) * 0.5f}, {0.02f, 0.3f, (kGutterFrom - kBedBack) * 0.5f}, TagWall,
                0.1f, 0.12f);
        // The glass at the back stops coins riding home with the shelf: it sits just above it.
        box({0, kShelfTop + 0.15f + 0.0006f, -0.175f}, {W, 0.15f, 0.005f}, TagWall, 0.1f, 0.1f);
        shelf = box(shelfAt(0.0f), {W - 0.001f, kShelfTop * 0.5f - 0.0002f, 0.12f}, TagShelf, 0.1f, 0.16f, true);
        system.OptimizeBroadPhase();
    }
    ~World()
    {
        for (JPH::BodyID id : coins)
            destroy(id);
    }
    static glm::vec3 shelfAt(float out) { return {0.0f, kShelfTop * 0.5f, -0.165f + out}; }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& mf, JPH::ContactSettings&) override
    {
        if (hitSpeed(a, b, mf) > 0.25f)
            ++clinks;
    }
};

CoinPusher::CoinPusher(uint64_t seed, int coins) : m(std::make_unique<World>()), m_rng(seed)
{
    // Filled the way an attendant does: scattered over the shelf and the bed, then
    // fed and left to run until coins go over the edge about as fast as they go in.
    for (int i = 0; i < coins; ++i) {
        const bool up = i % 4 == 0;
        add({m_rng.range(-0.9f, 0.9f) * (kHalfWidth - kCoinR), (up ? kShelfTop : 0.0f) + 0.01f + 0.0035f * float(i / 12),
             up ? m_rng.range(-0.15f, -0.06f) : m_rng.range(-0.02f, kEdge - 0.03f)},
            glm::angleAxis(m_rng.range(0.0f, kTau), glm::vec3(0, 1, 0)));
    }
    for (int i = 0; i < 60 * 240 && m_won + m_lost < 60; ++i) {
        if (i > 300 && i % 20 == 0)
            drop(m_rng.range(-1.0f, 1.0f));
        step(1.0f / 60.0f, {0.0f, -kG, 0.0f});
    }
    m_won = m_lost = m_clinks = 0;
}
CoinPusher::~CoinPusher() = default;

CoinPusher::CoinPusher(uint64_t seed, const std::string& file) : m(std::make_unique<World>()), m_rng(seed)
{
    std::ifstream in(file);
    in >> m_time;
    for (Placed p; in >> p.position.x >> p.position.y >> p.position.z >> p.rotation.w >> p.rotation.x >> p.rotation.y >> p.rotation.z;)
        add(p.position, glm::normalize(p.rotation));
    m_shelf = kStroke * (0.5f - 0.5f * std::cos(m_time / kPeriod * kTau));
    m->bodies().SetPosition(m->shelf, JPH::RVec3(toJolt(World::shelfAt(m_shelf) * kScale)), JPH::EActivation::Activate);
}

bool CoinPusher::save(const std::string& file) const
{
    std::ofstream out(file);
    out << std::fmod(m_time, kPeriod) << '\n';
    for (const Placed& p : m_coins)
        out << p.position.x << ' ' << p.position.y << ' ' << p.position.z << ' ' << p.rotation.w << ' ' << p.rotation.x << ' '
            << p.rotation.y << ' ' << p.rotation.z << '\n';
    return bool(out);
}

bool CoinPusher::add(const glm::vec3& at, const glm::quat& turn)
{
    if (m->coins.size() >= size_t(kMax))
        return false;
    JPH::BodyCreationSettings s(m->coin, JPH::RVec3(toJolt(at * kScale)), toJolt(turn), JPH::EMotionType::Dynamic, kMoving);
    s.mRestitution = 0.15f;
    s.mFriction = 0.16f;
    s.mAngularDamping = 0.2f;
    s.mMaxLinearVelocity = 1000.0f;
    s.mAllowSleeping = false; // the ship never stops moving
    m->coins.push_back(m->bodies().CreateAndAddBody(s, JPH::EActivation::Activate));
    m_coins.push_back({at, turn});
    return true;
}

bool CoinPusher::drop(float x)
{
    // Down a chute behind the glass front and onto the shelf, on edge and tipping forward.
    const float across = std::clamp(x, -1.0f, 1.0f) * (kHalfWidth - 0.03f) + m_rng.range(-0.003f, 0.003f);
    return add({across, kShelfTop + 0.10f, -0.135f}, glm::angleAxis(m_rng.range(1.1f, 1.4f), glm::vec3(1, 0, 0)));
}

void CoinPusher::step(float dt, const glm::vec3& gravity)
{
    m->setGravity(gravity);
    constexpr float tick = 1.0f / 120.0f;
    for (m_left += dt; m_left >= tick; m_left -= tick) {
        m_time += tick;
        m_shelf = kStroke * (0.5f - 0.5f * std::cos(m_time / kPeriod * kTau));
        m->bodies().MoveKinematic(m->shelf, JPH::RVec3(toJolt(World::shelfAt(m_shelf) * kScale)), JPH::Quat::sIdentity(), tick);
        m->system.Update(tick, 1, &m->temp, &m->jobs);
    }
    m_clinks += std::exchange(m->clinks, 0);
    for (size_t i = 0; i < m->coins.size();) {
        m_coins[i] = m->placed(m->coins[i]);
        const glm::vec3& p = m_coins[i].position;
        if (p.y > -0.10f) {
            ++i;
            continue;
        }
        // Over the front is the player's; down the sides is the house's.
        (std::abs(p.x) < kHalfWidth && p.z > kEdge - kCoinR ? m_won : m_lost) += 1;
        m->destroy(m->coins[i]);
        m->coins[i] = m->coins.back();
        m->coins.pop_back();
        m_coins[i] = m_coins.back();
        m_coins.pop_back();
    }
}

} // namespace deck
