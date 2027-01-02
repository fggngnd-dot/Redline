#include "destruction/PropKnocks.h"

#include "World.h"
#include "props/StreetKit.h"

#include <redline/Log.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::destruction {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

// Each kind's loose body: a box (half sizes; y is the full height) and its
// weight. Real kit: a coin meter head on its post ~25 kg, a two-box
// newspaper stand ~45 kg, a cast-iron hydrant ~110 kg, a steel lamp post
// ~180 kg, a blue collection box ~60 kg (bolted down, it shears off).
struct LooseSpec {
    glm::vec3 half;
    float height;
    float mass;
};

LooseSpec looseSpec(StreetPropKind k)
{
    switch (k) {
    case StreetPropKind::Lamp: return {{0.14f, 0.0f, 0.14f}, 3.8f, 180.0f};
    case StreetPropKind::Hydrant: return {{0.18f, 0.0f, 0.18f}, 0.8f, 110.0f};
    case StreetPropKind::TrashCan: return {{0.28f, 0.0f, 0.28f}, 0.9f, 30.0f};
    case StreetPropKind::Bench: return {{1.1f, 0.0f, 0.3f}, 0.8f, 70.0f};
    case StreetPropKind::Payphone: return {{0.28f, 0.0f, 0.2f}, 1.8f, 90.0f};
    case StreetPropKind::Pallets: return {{0.6f, 0.0f, 0.5f}, 1.1f, 60.0f};
    case StreetPropKind::Newsboxes: return {{0.45f, 0.0f, 0.25f}, 1.05f, 45.0f};
    case StreetPropKind::ParkingMeter: return {{0.1f, 0.0f, 0.1f}, 1.35f, 25.0f};
    case StreetPropKind::BikeRack: return {{0.55f, 0.0f, 0.06f}, 0.85f, 20.0f};
    case StreetPropKind::Mailbox: return {{0.3f, 0.0f, 0.27f}, 1.25f, 60.0f};
    case StreetPropKind::TrashBags: return {{0.4f, 0.0f, 0.35f}, 0.6f, 12.0f};
    case StreetPropKind::StopSign:
    case StreetPropKind::StopSignYellow: return {{0.25f, 0.0f, 0.04f}, 2.2f, 15.0f};
    default: return {{0.3f, 0.0f, 0.3f}, 1.0f, 50.0f};
    }
}

// The same for one prop: vvslov's model's own size where it stands there (a 9 m cobra-head pole, not the
// older 3.8 m post), the kind's weight.
LooseSpec looseSpec(const StreetProp& p)
{
    LooseSpec l = looseSpec(p.kind);
    glm::vec3 half;
    float height;
    if (streetkit::looseBox(p, half, height)) {
        l.half = half;
        l.height = height;
    }
    return l;
}

const JPH::Shape* looseShape(const StreetProp& p)
{
    static std::array<JPH::RefConst<JPH::Shape>, size_t(StreetPropKind::Count)> shapes;
    static std::vector<JPH::RefConst<JPH::Shape>> pieceShapes = std::vector<JPH::RefConst<JPH::Shape>>(size_t(streetkit::pieceCount()));
    JPH::RefConst<JPH::Shape>& s = streetkit::available(p.piece) ? pieceShapes[size_t(p.piece)] : shapes[size_t(p.kind)];
    if (!s) {
        const LooseSpec l = looseSpec(p);
        const float r = std::min({0.03f, l.half.x * 0.5f, l.half.z * 0.5f});
        s = new JPH::BoxShape(JPH::Vec3(l.half.x, l.height * 0.5f, l.half.z), r);
    }
    return s.GetPtr();
}

uint32_t next(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(next(s) & 0xFFFFFF) / float(0xFFFFFF); }

} // namespace

float PropKnocks::breakSpeed(StreetPropKind kind)
{
    switch (kind) {
    case StreetPropKind::TrashBags: return 1.0f;   // shoved along
    case StreetPropKind::TrashCan: return 1.5f;    // (free-standing)
    case StreetPropKind::Pallets: return 2.0f;
    case StreetPropKind::Newsboxes: return 2.0f;   // chained together, not bolted
    case StreetPropKind::ParkingMeter: return 3.0f; // the post bends at the base
    case StreetPropKind::StopSign:
    case StreetPropKind::StopSignYellow: return 3.0f; // a pipe in the ground
    case StreetPropKind::BikeRack: return 3.5f;
    case StreetPropKind::Bench: return 3.5f;
    case StreetPropKind::Mailbox: return 4.0f;     // four anchor bolts shear
    case StreetPropKind::Payphone: return 5.0f;
    case StreetPropKind::Hydrant: return 6.0f;     // breakaway flange (made to snap off)
    case StreetPropKind::Lamp: return 9.0f;        // breakaway base, ~30 km/h+
    default: return -1.0f;                         // utility boxes, dumpsters, manholes stay put
    }
}

PropKnocks::PropKnocks(std::shared_ptr<const World> world, redline::physics::PhysicsWorld& physics)
    : m_world(std::move(world)), m_physics(physics)
{
}

PropKnocks::~PropKnocks()
{
    for (KnockedProp& k : m_knocked)
        if (!k.body.IsInvalid())
            m_physics.removeAndDestroy(k.body);
    for (const KnockedProp& k : m_knocked)
        setStreetPropKnocked(k.prop, false);
}

const std::vector<StreetProp>& PropKnocks::block(int bx, int bz)
{
    auto it = m_blocks.find({bx, bz});
    if (it == m_blocks.end()) {
        if (m_blocks.size() > 600)
            m_blocks.clear();
        std::vector<StreetProp> props;
        if (bx >= 0 && bz >= 0 && bx < m_world->blocksPerSide() && bz < m_world->blocksPerSide())
            streetPropsForBlock(*m_world, bx, bz, props);
        it = m_blocks.emplace(std::pair{bx, bz}, std::move(props)).first;
    }
    return it->second;
}

void PropKnocks::step(float dt, const std::vector<PropKnocker>& knockers, const glm::vec3& viewer)
{
    const World& w = *m_world;
    for (const PropKnocker& k : knockers) {
        const float speed = glm::length(glm::vec2(k.velocity.x, k.velocity.z));
        if (speed < 1.0f)
            continue;
        const glm::quat inv = glm::inverse(k.rotation);
        const int bx0 = w.blockX(k.position.x - 4.0f), bx1 = w.blockX(k.position.x + 4.0f);
        const int bz0 = w.blockZ(k.position.z - 4.0f), bz1 = w.blockZ(k.position.z + 4.0f);
        for (int bz = bz0; bz <= bz1; ++bz)
            for (int bx = bx0; bx <= bx1; ++bx)
                for (const StreetProp& p : block(bx, bz)) {
                    const float needs = breakSpeed(p.kind);
                    if (needs <= 0.0f || speed < needs || streetPropKnocked(p))
                        continue;
                    const LooseSpec l = looseSpec(p);
                    const glm::vec3 local = inv * (p.position - k.position);
                    const float r = std::max(l.half.x, l.half.z) * 0.8f;
                    if (std::abs(local.x) > k.halfExtents.x + r || std::abs(local.z - k.centreZ) > k.halfExtents.z + r)
                        continue;
                    if (local.y > k.halfExtents.y * 2.0f || local.y + l.height < -0.3f)
                        continue; // passing over (a bridge) or under it
                    knock(p, k);
                }
    }
    // Loose ones: follow their bodies, settle the still ones, cap how many fly.
    JPH::BodyInterface& bi = m_physics.bodies();
    int loose = 0;
    for (KnockedProp& k : m_knocked) {
        k.age += dt;
        if (k.body.IsInvalid())
            continue;
        JPH::RVec3 pos;
        JPH::Quat rot;
        bi.GetPositionAndRotation(k.body, pos, rot);
        k.rotation = toGlm(rot);
        k.position = toGlm(JPH::Vec3(pos)) - k.rotation * k.centreOffset;
        const float v = toGlm(bi.GetLinearVelocity(k.body)).length() > 0.0f ? glm::length(toGlm(bi.GetLinearVelocity(k.body))) : 0.0f;
        k.still = v < 0.15f ? k.still + dt : 0.0f;
        ++loose;
    }
    for (size_t i = 0; i < m_knocked.size(); ++i) {
        KnockedProp& k = m_knocked[i];
        if (k.body.IsInvalid())
            continue;
        if (k.still > 1.5f || k.age > 30.0f || (loose > kMaxLoose && k.age > 1.0f)) {
            m_physics.removeAndDestroy(k.body); // lies where it stopped, drawn only
            k.body = JPH::BodyID();
            --loose;
        }
    }
    // The city sets them back up while nobody's around.
    for (size_t i = m_knocked.size(); i-- > 0;) {
        KnockedProp& k = m_knocked[i];
        const float d = glm::length(glm::vec2(k.prop.position.x - viewer.x, k.prop.position.z - viewer.z));
        const float d2 = glm::length(glm::vec2(k.position.x - viewer.x, k.position.z - viewer.z));
        k.unseen = std::min(d, d2) > kOutOfSight ? k.unseen + dt : 0.0f;
        if (k.unseen > kPutBackAfter && k.body.IsInvalid())
            putBack(i);
    }
}

void PropKnocks::knock(const StreetProp& p, const PropKnocker& k)
{
    setStreetPropKnocked(p, true);
    KnockedProp kp;
    kp.prop = p;
    kp.position = p.position;
    kp.rotation = glm::angleAxis(p.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    const LooseSpec l = looseSpec(p);
    kp.centreOffset = {0.0f, l.height * 0.5f + 0.01f, 0.0f};
    const glm::vec3 centre = kp.position + kp.rotation * kp.centreOffset;
    kp.body = m_physics.addDynamic(looseShape(p), centre, kp.rotation, l.mass, 0.5f, 0.15f);
    // Thrown ahead of the car a little faster than it's going (it's light and
    // the bumper's still pushing), tipped over away from the hit, spinning.
    const float speed = glm::length(k.velocity);
    const glm::vec3 along = speed > 0.1f ? k.velocity / speed : k.rotation * glm::vec3(0, 0, 1);
    const float share = std::clamp(1.0f - l.mass / (l.mass + k.mass) * 6.0f, 0.4f, 1.05f);
    const glm::vec3 side = glm::normalize(glm::cross(along, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f));
    const glm::vec3 v = along * speed * share + side * (unit(m_seed) - 0.5f) * speed * 0.3f +
                        glm::vec3(0.0f, std::min(0.6f + speed * 0.12f, 3.5f), 0.0f);
    JPH::BodyInterface& bi = m_physics.bodies();
    bi.SetLinearVelocity(kp.body, toJolt(v));
    // Tipping: the base is held while the top keeps going, so it rotates about the axis across the push.
    const glm::vec3 spin = side * (-speed * 0.9f / std::max(l.height, 0.5f)) * (1.0f + 0.4f * (unit(m_seed) - 0.5f)) +
                           glm::vec3(0.0f, (unit(m_seed) - 0.5f) * 3.0f, 0.0f);
    bi.SetAngularVelocity(kp.body, toJolt(spin));
    m_knocked.push_back(kp);
    glm::vec3 lo, hi;
    if (streetPropCollider(p, lo, hi)) {
        const float cs = m_world->chunkSize();
        m_rebuilds.push_back({int(std::floor((p.position.x - m_world->origin().x) / cs)), int(std::floor((p.position.z - m_world->origin().y) / cs))});
    }
    m_events.push_back({p.kind, p.position, speed});
}

void PropKnocks::putBack(size_t index)
{
    KnockedProp& k = m_knocked[index];
    if (!k.body.IsInvalid())
        m_physics.removeAndDestroy(k.body);
    setStreetPropKnocked(k.prop, false);
    glm::vec3 lo, hi;
    if (streetPropCollider(k.prop, lo, hi)) {
        const float cs = m_world->chunkSize();
        m_rebuilds.push_back({int(std::floor((k.prop.position.x - m_world->origin().x) / cs)),
                              int(std::floor((k.prop.position.z - m_world->origin().y) / cs))});
    }
    m_knocked.erase(m_knocked.begin() + std::ptrdiff_t(index));
}

void PropKnocks::clear()
{
    while (!m_knocked.empty())
        putBack(m_knocked.size() - 1);
}

int PropKnocks::knockNear(const glm::vec3& point, float radius, const glm::vec3& velocity)
{
    const World& w = *m_world;
    int n = 0;
    PropKnocker k;
    k.velocity = velocity;
    k.rotation = glm::quatLookAt(glm::length(velocity) > 0.1f ? -glm::normalize(velocity) : glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
    for (int bz = w.blockZ(point.z - radius); bz <= w.blockZ(point.z + radius); ++bz)
        for (int bx = w.blockX(point.x - radius); bx <= w.blockX(point.x + radius); ++bx)
            for (const StreetProp& p : block(bx, bz))
                if (breakSpeed(p.kind) > 0.0f && !streetPropKnocked(p) && glm::length(p.position - point) < radius) {
                    k.position = p.position;
                    knock(p, k);
                    ++n;
                }
    return n;
}

std::vector<glm::vec3> PropKnocks::gushers() const
{
    std::vector<glm::vec3> out;
    for (const KnockedProp& k : m_knocked)
        if (k.prop.kind == StreetPropKind::Hydrant)
            out.push_back(k.prop.position);
    return out;
}

std::vector<glm::ivec2> PropKnocks::takeCollisionRebuilds() { return std::exchange(m_rebuilds, {}); }
std::vector<PropKnockEvent> PropKnocks::takeEvents() { return std::exchange(m_events, {}); }

} // namespace sandbox::destruction
