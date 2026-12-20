#include "infra/Bridges.h"

#include "services/Places.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>

namespace sandbox::infra {

namespace {

// Game-length timings (seconds). A real opening takes about eight minutes
// gate to gate (Multnomah County, Chicago DOT); this one takes four to five.
constexpr float kYellow = 4.0f;       // lights yellow before red (MUTCD: 3-6 s)
constexpr float kGateTravel = 8.0f;   // a gate arm coming down or going up
constexpr float kClearNeeded = 2.5f;  // the deck seen empty this long before the exit gates
constexpr float kClearGiveUp = 90.0f; // nobody's cleared off (a stalled car, a fight on the deck): call it off
constexpr float kExitGatesWait = 1.5f; // after the exit gates are down
constexpr float kLockTime = 3.0f;     // locks pulled or driven home
constexpr float kHoldMin = 15.0f;     // up at least this long
constexpr float kBreather = 90.0f;    // traffic gets at least this long between openings
constexpr float kAnswerDelay = 7.5f;  // the tender answers once the boat's horn signal is done
// The leaves' drive: about 1 degree a second at full speed, easing in and out.
constexpr float kMaxRate = 0.0175f;   // rad/s
constexpr float kAccel = 0.004f;      // rad/s^2
constexpr float kSeatRate = 0.004f;   // creeping down the last few degrees onto the shoes

JPH::RefConst<JPH::Shape> box(const glm::vec3& half)
{
    return new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.02f);
}

// One leaf: the deck slab and the railings along both edges, trunnion at the origin.
JPH::RefConst<JPH::Shape> leafShape(float length, float halfWidth)
{
    const float drop = BridgeSystem::kTrunnionDrop;
    JPH::StaticCompoundShapeSettings s;
    auto add = [&](glm::vec3 c, glm::vec3 half) { s.AddShape(JPH::Vec3(c.x, c.y, c.z), JPH::Quat::sIdentity(), box(half)); };
    add({length * 0.5f, drop - 0.45f, 0.0f}, {length * 0.5f, 0.45f, halfWidth});
    // The roadway runs the full four lanes, like the fixed approaches; a low
    // steel curb and the railing stand in the last 45 cm of each edge.
    for (float side : {-1.0f, 1.0f})
        add({length * 0.5f, drop + 0.6f, side * (halfWidth - 0.225f)}, {length * 0.5f, 0.6f, 0.225f});
    return s.Create().Get();
}

glm::vec2 alongDir(const MovableBridge& b) { return b.axis == 0 ? glm::vec2(1, 0) : glm::vec2(0, 1); }

} // namespace

const char* phaseName(BridgePhase p)
{
    switch (p) {
    case BridgePhase::Down: return "down";
    case BridgePhase::Warning: return "warning";
    case BridgePhase::Gates: return "gates";
    case BridgePhase::Clearing: return "clearing";
    case BridgePhase::ExitGates: return "exit gates";
    case BridgePhase::Unlock: return "unlocking";
    case BridgePhase::Raising: return "raising";
    case BridgePhase::Open: return "open";
    case BridgePhase::Lowering: return "lowering";
    case BridgePhase::Lock: return "locking";
    case BridgePhase::GatesUp: return "gates up";
    }
    return "?";
}

BridgeSystem::BridgeSystem(const World& world, redline::physics::PhysicsWorld& physics) : m_world(world), m_physics(physics)
{
    const auto& specs = world.movableBridges();
    m_states.resize(specs.size());
    m_answerIn.assign(specs.size(), -1.0f);
    for (const MovableBridge& b : specs) {
        std::string street = b.axis == 0 ? services::streetAlongX(b.line) : services::streetAlongZ(b.line);
        if (street.empty())
            street = "Kessick";
        // "Stake St" -> "Stake St Bridge"; a street already called "... Bridge" stays.
        m_names.push_back(street.find("Bridge") != std::string::npos ? street : street + " Bridge");
    }
}

BridgeSystem::~BridgeSystem()
{
    for (int i = 0; i < count(); ++i)
        dropBodies(i);
}

float BridgeSystem::leafLength(int i) const
{
    const MovableBridge& b = spec(i);
    return (b.a1 - b.a0) * 0.5f - 0.04f; // a hand's width between the tips
}

LeafPose BridgeSystem::leaf(int i, int side) const
{
    const MovableBridge& b = spec(i);
    const BridgeState& s = m_states[size_t(i)];
    LeafPose p;
    p.length = leafLength(i);
    const float along = side == 0 ? b.a0 : b.a1;
    p.trunnion = b.at(along, b.deck - kTrunnionDrop, 0.0f);
    // Leaf frame: +X toward the tip. Street along X: +X is world +X; along Z: a
    // turn of -90 degrees about Y takes +X to world +Z. The a1 leaf faces back.
    glm::quat q = b.axis == 0 ? glm::quat(1, 0, 0, 0) : glm::angleAxis(-1.5707963f, glm::vec3(0, 1, 0));
    if (side == 1)
        q = q * glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));
    const float a = s.broken[side] ? s.frozen[side] : s.angle;
    p.rotation = q * glm::angleAxis(a, glm::vec3(0, 0, 1)); // +X swings up toward +Y
    return p;
}

void BridgeSystem::gatePivot(int i, int gate, glm::vec3& pivot, glm::vec3& along, glm::vec3& across) const
{
    const MovableBridge& b = spec(i);
    const glm::vec2 d = alongDir(b);
    const bool farEnd = gate >= 2;
    const glm::vec2 inbound = farEnd ? -d : d;          // traffic driving onto the bridge at this end
    const glm::vec2 right = rightOf(inbound);           // its lane is on the right
    const bool entry = (gate % 2) == 0;                 // entry gate: across the inbound lane
    const glm::vec2 kerbSide = entry ? right : -right;
    const float end = farEnd ? b.a1 + 1.4f : b.a0 - 1.4f;
    const glm::vec2 c = b.axis == 0 ? glm::vec2(end, b.across) : glm::vec2(b.across, end);
    const glm::vec2 p = c + kerbSide * (b.halfWidth - 0.3f); // on the curb, outside the lanes
    pivot = {p.x, b.deck + 1.0f, p.y};
    along = glm::vec3(-kerbSide.x, 0.0f, -kerbSide.y);  // the arm reaches out toward the centre line
    across = glm::vec3(inbound.x, 0.0f, inbound.y);
}

float BridgeSystem::gateDown(int i, int gate) const
{
    const BridgeState& s = m_states[size_t(i)];
    if (s.gateBroken[gate])
        return 0.0f; // nothing left to lower
    return (gate % 2) == 0 ? s.entryGate : s.exitGate;
}

glm::vec3 BridgeSystem::houseAt(int i) const
{
    return spec(i).house();
}

void BridgeSystem::emit(BridgeEvent::Kind k, int i, glm::vec3 at)
{
    if (m_events.size() < 256)
        m_events.push_back({k, i, at});
}

std::vector<BridgeEvent> BridgeSystem::takeEvents()
{
    std::vector<BridgeEvent> out;
    out.swap(m_events);
    return out;
}

void BridgeSystem::enter(int i, BridgePhase p)
{
    BridgeState& s = m_states[size_t(i)];
    const MovableBridge& b = spec(i);
    const glm::vec2 c = b.centre();
    const glm::vec3 mid{c.x, b.deck, c.y};
    const BridgePhase was = s.phase;
    s.phase = p;
    s.timer = 0.0f;
    switch (p) {
    case BridgePhase::Warning: s.light = Signal::Yellow; break;
    case BridgePhase::Gates:
        s.light = Signal::Red;
        s.bell = true;
        emit(BridgeEvent::Kind::BellOn, i, houseAt(i));
        emit(BridgeEvent::Kind::GatesMoving, i, mid);
        break;
    case BridgePhase::Clearing: s.clearFor = 0.0f; break;
    case BridgePhase::ExitGates: emit(BridgeEvent::Kind::GatesMoving, i, mid); break;
    case BridgePhase::Unlock:
        s.bell = false;
        emit(BridgeEvent::Kind::BellOff, i, houseAt(i));
        emit(BridgeEvent::Kind::Unlock, i, mid);
        break;
    case BridgePhase::Raising:
        s.rate = 0.0f;
        ++s.openings;
        emit(BridgeEvent::Kind::MotorOn, i, mid);
        break;
    case BridgePhase::Open:
        s.rate = 0.0f;
        emit(BridgeEvent::Kind::MotorOff, i, mid);
        break;
    case BridgePhase::Lowering:
        s.rate = 0.0f;
        s.requested = false;
        emit(BridgeEvent::Kind::MotorOn, i, mid);
        break;
    case BridgePhase::Lock:
        s.angle = 0.0f;
        s.rate = 0.0f;
        emit(BridgeEvent::Kind::MotorOff, i, mid);
        emit(BridgeEvent::Kind::Seated, i, mid);
        emit(BridgeEvent::Kind::Lock, i, mid);
        break;
    case BridgePhase::GatesUp:
        s.bell = true;
        emit(BridgeEvent::Kind::BellOn, i, houseAt(i));
        emit(BridgeEvent::Kind::GatesMoving, i, mid);
        break;
    case BridgePhase::Down:
        s.light = Signal::Green;
        if (s.bell)
            emit(BridgeEvent::Kind::BellOff, i, houseAt(i));
        s.bell = false;
        s.entryGate = s.exitGate = 0.0f;
        if (was == BridgePhase::GatesUp)
            s.sinceClosed = 0.0f;
        break;
    }
}

bool BridgeSystem::request(int i, glm::vec3 boatAt, bool quiet)
{
    if (i < 0 || i >= count())
        return false;
    BridgeState& s = m_states[size_t(i)];
    if (!quiet)
        emit(BridgeEvent::Kind::HornRequest, i, boatAt);
    if (s.broken[0] || s.broken[1]) {
        emit(BridgeEvent::Kind::HornRefuse, i, houseAt(i));
        return false;
    }
    s.holdTimer = std::max(s.holdTimer, 3.0f);
    if (s.phase == BridgePhase::Lowering || s.phase == BridgePhase::Lock) {
        // Coming down already: five short, ask again once it's down.
        s.requested = true;
        emit(BridgeEvent::Kind::HornRefuse, i, houseAt(i));
        return false;
    }
    s.requested = true;
    m_answerIn[size_t(i)] = kAnswerDelay;
    return true;
}

void BridgeSystem::hold(int i)
{
    if (i >= 0 && i < count())
        m_states[size_t(i)].holdTimer = std::max(m_states[size_t(i)].holdTimer, 2.5f);
}

bool BridgeSystem::openForBoats(int i) const
{
    const BridgeState& s = m_states[size_t(i)];
    if (s.broken[0] || s.broken[1])
        return false;
    return s.phase == BridgePhase::Open || (s.phase == BridgePhase::Raising && s.angle > kMaxAngle * 0.97f);
}

bool BridgeSystem::closedToTraffic(int i) const
{
    const BridgeState& s = m_states[size_t(i)];
    if (s.broken[0] || s.broken[1])
        return true;
    switch (s.phase) {
    case BridgePhase::Down: return false;
    case BridgePhase::GatesUp: return s.entryGate > 0.25f;
    default: return true;
    }
}

bool BridgeSystem::stripClosed(int axis, int line, int k) const
{
    const int i = m_world.movableBridgeAt(axis, line, k);
    return i >= 0 && closedToTraffic(i);
}

int BridgeSystem::bridgeAhead(glm::vec2 p, glm::vec2 dir, float reach, float* distance) const
{
    int best = -1;
    float bestD = reach;
    for (int i = 0; i < count(); ++i) {
        const MovableBridge& b = spec(i);
        const glm::vec2 rel = b.centre() - p;
        const float ahead = glm::dot(rel, dir);
        const float side = std::abs(rel.x * dir.y - rel.y * dir.x);
        if (ahead > -8.0f && ahead < bestD && side < 45.0f) {
            bestD = ahead;
            best = i;
        }
    }
    if (distance)
        *distance = bestD;
    return best;
}

int BridgeSystem::nearest(glm::vec2 p, float reach) const
{
    int best = -1;
    float bestD = reach;
    for (int i = 0; i < count(); ++i) {
        const float d = glm::length(spec(i).centre() - p);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void BridgeSystem::makeBodies(int i)
{
    BridgeState& s = m_states[size_t(i)];
    if (s.bodies)
        return;
    const JPH::RefConst<JPH::Shape> shape = leafShape(leafLength(i), spec(i).halfWidth);
    for (int side = 0; side < 2; ++side) {
        if (s.broken[side])
            continue;
        const LeafPose p = leaf(i, side);
        // On the Static layer: the leaf is the road over the channel, and the
        // static-only ground rays (traffic turning ghosts into real cars,
        // spawning, solidAhead) must find it like the deck either side.
        s.leaf[side] = m_physics.addKinematic(shape.GetPtr(), p.trunnion, p.rotation, redline::physics::Layers::Static);
    }
    s.bodies = true;
}

void BridgeSystem::dropBodies(int i)
{
    BridgeState& s = m_states[size_t(i)];
    if (!s.bodies)
        return;
    for (int side = 0; side < 2; ++side)
        if (!s.leaf[side].IsInvalid()) {
            m_physics.removeAndDestroy(s.leaf[side]);
            s.leaf[side] = JPH::BodyID();
        }
    s.bodies = false;
}

void BridgeSystem::breakLeaf(int i, int side)
{
    if (i < 0 || i >= count() || side < 0 || side > 1)
        return;
    BridgeState& s = m_states[size_t(i)];
    if (s.broken[side])
        return;
    s.frozen[side] = s.angle;
    s.broken[side] = true;
    if (!s.leaf[side].IsInvalid()) {
        m_physics.removeAndDestroy(s.leaf[side]);
        s.leaf[side] = JPH::BodyID();
    }
    if (s.bell)
        emit(BridgeEvent::Kind::BellOff, i, houseAt(i));
    if (s.phase == BridgePhase::Raising || s.phase == BridgePhase::Lowering)
        emit(BridgeEvent::Kind::MotorOff, i, houseAt(i));
    // The machinery stops where it is; the lights stay red, the gates down.
    s.bell = false;
    s.rate = 0.0f;
    s.light = Signal::Red;
    s.entryGate = s.exitGate = 1.0f;
}

void BridgeSystem::breakGate(int i, int gate)
{
    if (i >= 0 && i < count() && gate >= 0 && gate < 4)
        m_states[size_t(i)].gateBroken[gate] = true;
}

void BridgeSystem::openNow(int i)
{
    if (i < 0 || i >= count())
        return;
    m_states[size_t(i)].sinceClosed = 1e9f;
    request(i, houseAt(i));
}

void BridgeSystem::setAngle(int i, float angle)
{
    if (i < 0 || i >= count())
        return;
    BridgeState& s = m_states[size_t(i)];
    s.angle = std::clamp(angle, 0.0f, kMaxAngle);
    if (s.angle > 0.0f) {
        s.phase = s.angle >= kMaxAngle ? BridgePhase::Open : BridgePhase::Raising;
        s.light = Signal::Red;
        s.entryGate = s.exitGate = 1.0f;
        s.timer = 0.0f;
    } else {
        enter(i, BridgePhase::Down);
    }
}

void BridgeSystem::step(float dt, const DeckQuery& deck, glm::vec3 focus)
{
    const glm::vec2 here(focus.x, focus.z);
    for (int i = 0; i < count(); ++i) {
        BridgeState& s = m_states[size_t(i)];
        const MovableBridge& b = spec(i);
        s.timer += dt;
        s.sinceClosed += dt;
        s.holdTimer = std::max(0.0f, s.holdTimer - dt);
        float& answer = m_answerIn[size_t(i)];
        if (answer >= 0.0f) {
            answer -= dt;
            if (answer < 0.0f)
                emit(BridgeEvent::Kind::HornAnswer, i, houseAt(i));
        }
        const bool broken = s.broken[0] || s.broken[1];
        if (!broken) {
            // Gates follow the phase at their own pace.
            const bool entryDown = s.phase >= BridgePhase::Gates && s.phase <= BridgePhase::Lock;
            const bool exitDown = s.phase >= BridgePhase::ExitGates && s.phase <= BridgePhase::Lock;
            auto move = [&](float& g, bool down) { g = std::clamp(g + (down ? dt : -dt) / kGateTravel, 0.0f, 1.0f); };
            move(s.entryGate, entryDown);
            move(s.exitGate, exitDown);

            switch (s.phase) {
            case BridgePhase::Down:
                if (s.requested && s.sinceClosed >= kBreather)
                    enter(i, BridgePhase::Warning);
                break;
            case BridgePhase::Warning:
                if (s.timer >= kYellow)
                    enter(i, BridgePhase::Gates);
                break;
            case BridgePhase::Gates:
                if (s.entryGate >= 1.0f)
                    enter(i, BridgePhase::Clearing);
                break;
            case BridgePhase::Clearing: {
                // The tender looks the deck over: nobody left between the gates.
                const glm::vec2 lo2 = b.axis == 0 ? glm::vec2(b.a0 - 1.0f, b.across - b.halfWidth) : glm::vec2(b.across - b.halfWidth, b.a0 - 1.0f);
                const glm::vec2 hi2 = b.axis == 0 ? glm::vec2(b.a1 + 1.0f, b.across + b.halfWidth) : glm::vec2(b.across + b.halfWidth, b.a1 + 1.0f);
                const bool someone = deck && deck(i, lo2, hi2);
                s.clearFor = someone ? 0.0f : s.clearFor + dt;
                if (s.clearFor >= kClearNeeded) {
                    enter(i, BridgePhase::ExitGates);
                } else if (s.timer >= kClearGiveUp) {
                    // The tender won't raise a leaf with someone on it: five short
                    // to the boat, the gates back up, and traffic gets its breather
                    // before anyone asks again.
                    s.requested = false;
                    emit(BridgeEvent::Kind::HornRefuse, i, houseAt(i));
                    enter(i, BridgePhase::GatesUp);
                }
                break;
            }
            case BridgePhase::ExitGates:
                if (s.exitGate >= 1.0f && s.timer >= kGateTravel + kExitGatesWait)
                    enter(i, BridgePhase::Unlock);
                break;
            case BridgePhase::Unlock:
                if (s.timer >= kLockTime)
                    enter(i, BridgePhase::Raising);
                break;
            case BridgePhase::Raising: {
                const float left = kMaxAngle - s.angle;
                const float stopRate = std::sqrt(2.0f * kAccel * std::max(left, 0.0f));
                s.rate = std::min({s.rate + kAccel * dt, kMaxRate, std::max(stopRate, 0.002f)});
                s.angle = std::min(s.angle + s.rate * dt, kMaxAngle);
                if (s.angle >= kMaxAngle)
                    enter(i, BridgePhase::Open);
                break;
            }
            case BridgePhase::Open:
                if (s.timer >= kHoldMin && s.holdTimer <= 0.0f)
                    enter(i, BridgePhase::Lowering);
                break;
            case BridgePhase::Lowering: {
                const float stopRate = std::sqrt(2.0f * kAccel * s.angle);
                s.rate = std::min({s.rate + kAccel * dt, kMaxRate, std::max(stopRate, kSeatRate)});
                s.angle = std::max(s.angle - s.rate * dt, 0.0f);
                if (s.angle <= 0.0f)
                    enter(i, BridgePhase::Lock);
                break;
            }
            case BridgePhase::Lock:
                if (s.timer >= kLockTime)
                    enter(i, BridgePhase::GatesUp);
                break;
            case BridgePhase::GatesUp:
                if (s.entryGate <= 0.0f && s.exitGate <= 0.0f)
                    enter(i, BridgePhase::Down);
                break;
            }
        }

        // Every bridge keeps its leaves as bodies: a crew truck or a chase far
        // from the player is still a physics car, and it needs the road under it.
        // They only get moved while they move (a still kinematic body costs nothing).
        const float d = glm::length(b.centre() - here);
        if (d < kBodyRange)
            makeBodies(i);
        else if (d > kBodyRange + 150.0f)
            dropBodies(i);
        const bool moving = s.rate != 0.0f || s.angle != s.bodyAngle;
        if (s.bodies && (moving || s.bodyMoving))
            for (int side = 0; side < 2; ++side)
                if (!s.leaf[side].IsInvalid()) {
                    const LeafPose p = leaf(i, side);
                    m_physics.moveKinematic(s.leaf[side], p.trunnion, p.rotation, dt);
                }
        s.bodyMoving = moving; // one more step after it stops, to bring the velocity to zero
        s.bodyAngle = s.angle;
    }
}

} // namespace sandbox::infra
