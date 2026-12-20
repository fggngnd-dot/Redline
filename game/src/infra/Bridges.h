#pragma once
// Shy Town's bascule bridges in play (World::movableBridges()): every street
// that crosses the walled Kessick opens for boats the way a real one does.
//
// Each bridge is a double-leaf trunnion bascule (the "Chicago type"): two
// leaves pivot on trunnions at the river walls, balanced by counterweights in
// pits under the approaches, run by a tender from the bridge house. One
// opening follows the real order (MUTCD 4J, with game-length timings):
//
//   Down       green lights, gates up, leaves locked
//   Warning    a boat asked (horn: one prolonged, one short); lights to yellow
//   Gates      red lights, the bell, the entry gates come down
//   Clearing   the tender waits for the deck to be empty
//   ExitGates  the exit gates come down
//   Unlock     the centre and tail locks pull back
//   Raising    the leaves swing up to 72 degrees (about 75 s)
//   Open       held up while boats pass
//   Lowering   down again, slowing as they seat
//   Lock       locks driven home
//   GatesUp    gates up, the bell stops, green again
//
// Boats sound the request (33 CFR 117.15); the tender answers with the same
// signal, or five short blasts while the bridge is coming down. Traffic and
// people wait at the stop lines (streets::bridgeClosed). The leaves are real
// moving bodies (Jolt kinematic), so anything left on one slides off.
//
// Far from the player a bridge still runs (its timers and angle), it just has
// no bodies. Pure simulation: InfraView draws it, InfraAudio plays it.

#include "Streets.h"
#include "World.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace redline::physics { class PhysicsWorld; }

namespace sandbox::infra {

enum class BridgePhase : uint8_t { Down, Warning, Gates, Clearing, ExitGates, Unlock, Raising, Open, Lowering, Lock, GatesUp };
const char* phaseName(BridgePhase p);

struct BridgeEvent {
    enum class Kind : uint8_t {
        HornRequest, // a boat's one prolonged, one short
        HornAnswer,  // the bridge house: the same back, "opening"
        HornRefuse,  // five short: can't open now / closing
        BellOn, BellOff,
        GatesMoving, // gate arms swinging (motor whine)
        Unlock, Lock, // the locks' bars driven out / home (a heavy clank)
        MotorOn, MotorOff, // the leaves' machinery
        Seated,      // the leaves come down onto their shoes (a thump)
    };
    Kind kind = Kind::BellOn;
    int bridge = 0;
    glm::vec3 at{0.0f};
};

// Is anyone on bridge i's deck, or committed to it (a car already through
// the stop line turning onto it)? The game answers: traffic, people, the
// player. lo / hi: the deck as a world-space rectangle (x, z).
using DeckQuery = std::function<bool(int bridge, glm::vec2 lo, glm::vec2 hi)>;

struct BridgeState {
    BridgePhase phase = BridgePhase::Down;
    float timer = 0.0f;          // seconds in this phase
    float angle = 0.0f;          // the leaves (radians up from the road)
    float rate = 0.0f;           // rad/s
    float entryGate = 0.0f;      // 0 up .. 1 down
    float exitGate = 0.0f;
    bool bell = false;
    Signal light = Signal::Green;
    bool requested = false;      // a boat has asked
    float holdTimer = 0.0f;      // a boat is waiting to pass (refreshed while it waits)
    float sinceClosed = 1e9f;    // seconds since it last came down (a breather for the traffic)
    float clearFor = 0.0f;       // seconds the deck has been empty (Clearing)
    bool broken[2] = {false, false}; // a leaf brought down (destruction): it no longer moves
    float frozen[2] = {0.0f, 0.0f};  // a broken leaf's angle when it went
    bool gateBroken[4] = {false, false, false, false}; // gate arms snapped by a car
    int openings = 0;
    JPH::BodyID leaf[2];
    bool bodies = false;
    float bodyAngle = -1.0f;     // the angle the bodies were last moved to
    bool bodyMoving = false;
};

// A leaf's place: the trunnion (world), and the leaf's frame (+X toward the
// tip along the road, +Y up out of the deck, +Z across), raised by angle.
struct LeafPose {
    glm::vec3 trunnion{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    float length = 0.0f;
};

class BridgeSystem {
public:
    // Leaf geometry (metres, in the leaf's frame).
    static constexpr float kTrunnionDrop = 1.25f; // trunnion axle below the road surface
    static constexpr float kMaxAngle = 1.2566f;   // 72 degrees: fully open
    static constexpr float kBodyRange = 1e9f;     // leaves get physics bodies within this of the player (all of them)

    BridgeSystem(const World& world, redline::physics::PhysicsWorld& physics);
    ~BridgeSystem();
    BridgeSystem(const BridgeSystem&) = delete;
    BridgeSystem& operator=(const BridgeSystem&) = delete;

    int count() const { return int(m_states.size()); }
    const MovableBridge& spec(int i) const { return m_world.movableBridges()[size_t(i)]; }
    const BridgeState& state(int i) const { return m_states[size_t(i)]; }
    const std::string& name(int i) const { return m_names[size_t(i)]; }
    LeafPose leaf(int i, int side) const;
    float leafLength(int i) const;
    // Where a gate arm's pivot is and which way it points (world), for drawing.
    // gate: 0/1 the a0 end (entry lane, exit lane), 2/3 the a1 end.
    void gatePivot(int i, int gate, glm::vec3& pivot, glm::vec3& along, glm::vec3& across) const;
    float gateDown(int i, int gate) const;
    // The bridge house's door (world), on the a0 end's corner.
    glm::vec3 houseAt(int i) const;

    // One fixed step. `deck`: is anyone on a stretch of deck. `focus`: the
    // player (bodies come and go round it).
    void step(float dt, const DeckQuery& deck, glm::vec3 focus);

    // A boat at `boatAt` sounds for bridge i. Accepted: the bridge will open
    // (answers "opening" a moment later); refused: five short (it's coming
    // down) and the boat should wait and ask again.
    // quiet: the caller plays the boat's own horn (the player's).
    bool request(int i, glm::vec3 boatAt, bool quiet = false);
    // A boat waiting to pass, or under the bridge: keep it up. Call every step it's near.
    void hold(int i);
    // Fully up: safe to go through.
    bool openForBoats(int i) const;
    // Shut to traffic (gates coming down, down, or the leaves off their seats).
    bool closedToTraffic(int i) const;
    // Which bridge (if any) a strip is, and is it shut right now.
    bool stripClosed(int axis, int line, int k) const;

    // The bridge a boat at `p` heading `dir` (unit, xz) meets next within
    // `reach` metres, or -1; `distance` gets how far its middle is.
    int bridgeAhead(glm::vec2 p, glm::vec2 dir, float reach, float* distance = nullptr) const;
    // The nearest bridge to a point (within reach), or -1.
    int nearest(glm::vec2 p, float reach) const;

    std::vector<BridgeEvent> takeEvents();

    // The destruction thread's collapses: the leaf stops moving and its body
    // goes (its own falling pieces take its place). Safe at any time; the
    // bridge stays shut to traffic.
    void breakLeaf(int i, int side);
    // A car through a lowered gate snaps its arm.
    void breakGate(int i, int gate);

    // Dev and tests.
    void openNow(int i);    // as if a boat asked
    void setAngle(int i, float angle); // jump the leaves (and phase) to an angle (0: down, kMaxAngle: open)

private:
    void enter(int i, BridgePhase p);
    void makeBodies(int i);
    void dropBodies(int i);
    void emit(BridgeEvent::Kind k, int i, glm::vec3 at);

    const World& m_world;
    redline::physics::PhysicsWorld& m_physics;
    std::vector<BridgeState> m_states;
    std::vector<std::string> m_names;
    std::vector<BridgeEvent> m_events;
    std::vector<float> m_answerIn; // seconds until the bridge house answers a request (-1: none due)
};

} // namespace sandbox::infra
