#pragma once
// Boats (water milestone 2): each one a Jolt rigid body that the water
// holds up and pushes about (BoatHull.h), with an engine, a propeller and
// steering. Pure simulation like CarSystem: nothing here draws.
//
// Every boat has its own hull, weight, balance, power and windage in its
// BoatDesign, so each one floats, rides the waves, accelerates and turns its
// own way. Milestone 2 brings the first, the Big Shoulders 25 centre
// console; milestone 3 adds the rest of the roster.

#include "water/BoatHull.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::water {

class WaterSystem;

struct BoatDesign {
    std::string name;   // "Big Shoulders 25"
    std::string maker;  // parody yard
    std::string style;  // "centre console"
    HullShape hull;
    HydroTuning tuning;
    float mass = 2700.0f;                     // kg, ready to go (fuel, gear, one aboard)
    glm::vec3 centreOfMass{0.0f, 0.62f, -0.7f}; // hull frame
    // Engine and propeller.
    float power = 224000.0f;                  // W at the shaft (300 hp)
    float propEfficiency = 0.55f;
    float staticThrust = 9500.0f;             // N at full throttle, standing still
    float reverseShare = 0.4f;                // astern thrust as a share of ahead
    glm::vec3 propeller{0.0f, -0.12f, -4.3f}; // hull frame
    // Inboards (cruisers, the taxi, tugs): the shaft pushes straight ahead and a
    // rudder behind the prop steers in its wash. Others (outboards, jets, a paddle)
    // swing the thrust itself.
    bool inboard = false;
    glm::vec3 rudder{0.0f};                   // hull frame, inboards
    float propDisc = 0.12f;                   // m², the prop's swept area (wash over the rudder)
    float topSpeed = 20.0f;                   // m/s it should make flat out on calm water (the checks hold it to this)
    float maxSteer = 0.52f;                   // rad the outboard swings each way
    float lockAtSpeed = 0.6f;                 // share of full lock left at 20 m/s
    float steerRate = 0.6f;                   // rad/s the outboard swings (hydraulic helm)
    float throttleRate = 0.9f;                // throttle travel per second
    float spoolTime = 0.7f;                   // s for the engine to answer the throttle
    // The lower unit / keel below the prop: a small wing that grips sideways.
    float finArea = 0.13f;                    // m²
    // Roll damping from the chines and strakes (share of critical, while the hull is in the water).
    float rollDamping = 0.35f;
    // Sit-on boats (a jet ski, a canoe): the rider shifts their weight to keep it upright while aboard.
    // Righting moment per radian of heel, as a share of weight x 0.3 m.
    float riderBalance = 0.0f;
    float appendageDrag = 0.010f;             // m² (Cd x frontal area): gearcase, skeg, trim tabs
    // Wind on the topsides.
    float windageFront = 3.2f, windageSide = 7.0f; // m²
    float windageHeight = 1.4f;               // above the keel
    float windageForward = 0.6f;              // m ahead of midships (the bow blows off)
    // Aboard.
    glm::vec3 helmSeat{0.0f, 1.25f, -0.35f};  // the helmsman's hips, hull frame
    float deckY = 0.62f;                      // cockpit sole above the keel
    float maxRpm = 5800.0f;
    // Looks (BoatMeshes).
    glm::vec3 hullColour{0.93f, 0.93f, 0.91f};
    glm::vec3 stripeColour{0.06f, 0.16f, 0.32f};
    glm::vec3 bottomColour{0.55f, 0.08f, 0.07f};
    glm::vec3 deckColour{0.86f, 0.85f, 0.80f};
};

enum class BoatModel : int {
    WaveWeasel = 0,   // jet ski
    Muskrat14,        // aluminium jon boat, tiller outboard
    PaddleDuck,       // canoe
    Largemouth20,     // bass boat
    LazySusan22,      // tritoon pontoon
    BigShoulders25,   // centre console
    MarineUnitRib,    // police RIB
    Lightning39,      // offshore catamaran
    GoldCoast42,      // express cruiser
    WaterTaxi,        // Shy Town water taxi
    OreDog,           // harbour tug
    Brannigan,        // fireboat Cornelius Brannigan
    Count
};
const std::vector<BoatDesign>& boatCatalogue();
// The hull (water mesh of triangles) for each catalogue entry, built once.
const HullModel& boatHull(int model);

struct BoatControls {
    float throttle = 0.0f; // -1 full astern .. +1 full ahead
    float steer = 0.0f;    // -1 full left .. +1 full right
};

struct Boat {
    uint32_t id = 0;
    int model = 0;
    JPH::BodyID body;
    redline::physics::BoneTransform previous, current; // hull frame origin, for drawing between steps
    glm::vec3 velocity{0.0f}, angularVelocity{0.0f};
    BoatControls controls;     // what the helm asks for
    float throttle = 0.0f;     // the lever, where it is now (-1..1)
    float engine = 0.0f;       // how far the engine has answered (spooling)
    float steer = 0.0f;        // the outboard's angle (rad, + = turning right)
    float rpm = 0.0f;
    bool driven = false;
    // Left alone: held by mooring lines (bow and stern, at the dock) or riding to its anchor (bow only).
    bool moored = false, anchored = false;
    glm::vec3 mooringBow{0.0f}, mooringStern{0.0f};
    HydroMemory hydro;
    HydroForces last;          // the water's forces last step (HUD, camera, sound)
    float thrustNow = 0.0f;    // N
    float propDepth = 0.0f;    // m below the surface (negative: out of the water, ventilating)
    float slamShake = 0.0f;    // decays: camera kick and the thump
    bool asleep = false;       // tied up far from anyone: held still, no water forces worked out
};

class BoatSystem {
public:
    static constexpr int kSubsteps = 4; // the water's forces are worked out 4 times a step (240 Hz)

    explicit BoatSystem(redline::physics::PhysicsWorld& physics);
    ~BoatSystem();

    Boat* spawn(int model, const glm::vec3& position, float yaw);
    // A boat tied up alongside a dock: lines from the bow and stern to where it lies now.
    Boat* spawnMoored(int model, const glm::vec3& position, float yaw);
    void remove(Boat* boat);
    void clear();

    // Before the physics step: the water's forces, the engine, the wind (m/s, world xz).
    // Boats tied up or at anchor more than kAwakeRange from `focus` (the player) sleep where they are.
    void beforePhysics(WaterSystem& water, glm::vec2 wind, float dt, glm::vec3 focus = glm::vec3(0.0f), bool useFocus = false);
    static constexpr float kAwakeRange = 300.0f;
    // After it: positions and speeds for drawing and the driver.
    void afterPhysics(float dt);

    // The nearest boat whose hull comes within `reach` of `point`.
    Boat* nearest(const glm::vec3& point, float reach);
    Boat* find(JPH::BodyID body);
    const std::vector<std::unique_ptr<Boat>>& boats() const { return m_boats; }
    const BoatDesign& design(const Boat& b) const { return boatCatalogue()[size_t(b.model)]; }

    // Where the helmsman's hips are (world), and the boat's speed over the water (m/s).
    glm::vec3 helmPosition(const Boat& b) const;
    float speed(const Boat& b) const;
    // Trim (bow up, degrees) and heel (degrees, + = leaning right).
    float trim(const Boat& b) const;
    float heel(const Boat& b) const;
    // Let go: the boat drops its anchor where it is (no one aboard).
    void leave(Boat& b);
    void take(Boat& b); // someone at the helm: lines off, anchor up

private:
    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<Boat>> m_boats;
    std::vector<JPH::RefConst<JPH::Shape>> m_shapes; // per model
    uint32_t m_nextId = 1;
    std::vector<WakeRing> m_wakeRings; // scratch: the rings reaching the boat being worked out
};

} // namespace sandbox::water
