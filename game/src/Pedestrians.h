#pragma once
// People on the streets. They walk the sidewalks around the blocks, wait
// for the "walk" light (or a gap in the traffic) and cross at the
// crosswalks, stop to look at their phones, and react to what happens
// around them:
//
//   * a gun in the player's hand, a shot, a crash, someone run over: they
//     flee (running away through the streets), some cower or put their
//     hands up, and panic spreads through a crowd as people see others run;
//   * witnesses to a crime may call the police once they're safe (a phone
//     to the ear for a few seconds, then a report: see PoliceCall). The
//     police themselves come in a later milestone;
//   * a car that hits someone knocks them down as a ragdoll; they get up
//     and run, or stay down hurt (paramedics come later too).
//
// Each person is a small state machine, so daily routines (home, work,
// shops), EMS, fire and police behaviour can be added as new states and
// new kinds of Disturbance later. Pure simulation, like Player: nothing
// here draws anything.

#include "Animation.h"
#include "CharacterMeshes.h"
#include "Streets.h"
#include "Traffic.h"
#include "World.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {

// Something people notice and react to.
struct Disturbance {
    enum class Kind {
        WeaponShown, // someone holding a gun (the player, for now)
        Gunshot,
        Crash,       // cars colliding
        PersonHit,   // someone knocked down by a car
        Panic,       // people running and screaming
        Carjacking,
    };
    Kind kind = Kind::Panic;
    glm::vec3 position{0.0f};
    float radius = 10.0f;   // how far away people notice it
    bool crime = false;     // worth calling the police about
    uint32_t incident = 0;  // which incident (so several calls about one thing count as one)
    std::string what;       // for the police report, e.g. "a man waving a gun"
};

// A call to the police: what a witness reported, where and when.
struct PoliceCall {
    uint32_t incident = 0;
    float time = 0.0f;        // game seconds
    glm::vec3 position{0.0f}; // where it happened
    std::string what;
    int callers = 1;
};

// One kind of person: their body and clothes (the look is drawn by the game;
// the simulation only needs their height for the skeleton).
struct PedLook {
    CharacterLook look;
    int rig = 0; // index into PedestrianSystem::rigs()
    float walkSpeed = 1.35f;
    bool female = false;
    bool older = false;
};
// The people of Kaskaw: a fixed set of looks, the same every run.
const std::vector<PedLook>& pedLooks();

struct Pedestrian {
    enum class State {
        Walking,
        WaitingToCross,
        Crossing,
        Idle,          // standing: phone, window shopping, waiting
        Startled,      // stopped dead, looking at what happened
        Fleeing,
        Cowering,      // crouched, hands over the head
        HandsUp,       // a gun pointed their way from close by
        CallingPolice, // phone to the ear
        Ragdoll,       // knocked down, physics
        Down,          // lying hurt, waiting for help
        GettingUp,
    };

    uint32_t id = 0;
    int look = 0;
    uint64_t seed = 0;
    State state = State::Walking;
    float stateTime = 0.0f;

    glm::vec3 position{0.0f};  // feet
    float yaw = 0.0f;          // facing (0 = +Z)
    glm::vec2 velocity{0.0f};
    float walkSpeed = 1.35f;
    float inset = 2.8f;        // how far from the kerb they like to walk
    LocomotionState loco;

    // Where they're heading: corner `corner` of block (bx, bz)'s sidewalk.
    int bx = 0, bz = 0, corner = 0;
    int fromBx = 0, fromBz = 0, fromCorner = 0;
    bool crossingNext = false;     // the next leg crosses a road
    int crossLx = 0, crossLz = 0;  // the junction next to that crosswalk
    bool crossRoadAlongX = false;  // the road being crossed runs along X

    // Fear and what they saw.
    glm::vec3 threat{0.0f};
    float fear = 0.0f;              // 0 calm .. 1 terrified
    float reactIn = -1.0f;          // seconds until they react to something seen (a moment's delay)
    Disturbance pending;            // what they're about to react to
    uint32_t witnessed = 0;         // incident they saw (0 = none)
    std::string witnessedWhat;
    glm::vec3 witnessedWhere{0.0f};
    bool willCall = false;
    bool called = false;
    float calmIn = 0.0f;

    // Knocked down.
    // Staff at a counter (places/PlaceSystem): they keep to their post, never
    // wander off or run away (they duck behind the counter instead) and are
    // only removed by removeStaff().
    bool stationed = false;
    glm::vec3 post{0.0f};
    float postYaw = 0.0f;

    std::unique_ptr<redline::physics::HumanoidRagdoll> ragdoll;
    float injury = 0.0f;            // 0 fine .. 1 badly hurt (stays down)
    float stillTime = 0.0f;
    redline::physics::HumanoidPose getUpFrom;
    glm::vec3 getUpPelvisFrom{0.0f};

    // Every bone, this step and last (for smooth drawing).
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> bones{}, previousBones{};
};

struct PedestrianStats {
    int total = 0, walking = 0, crossing = 0, waiting = 0, fleeing = 0, cowering = 0, calling = 0, down = 0, ragdolls = 0;
};

class PedestrianSystem {
public:
    explicit PedestrianSystem(redline::physics::PhysicsWorld& physics);
    ~PedestrianSystem();

    void clear();
    // One step. `centre`: the player (people live around them). `cars`: the
    // cars around, to be hit by. `disturbances`: what happened this step.
    void step(const World& world, const glm::vec3& centre, const std::vector<TrafficObstacle>& cars,
              const std::vector<Disturbance>& disturbances, float time, float dt);
    // After the physics step: knocked-down people follow their ragdolls.
    void afterPhysics();
    // Someone pulled out of their car (carjacking): they run.
    // A member of staff standing at `feet` facing `yaw` (see Pedestrian::stationed).
    uint32_t spawnStaff(const glm::vec3& feet, float yaw, int look);
    void removeStaff(uint32_t id);
    void spawnFleeing(const World& world, const glm::vec3& feet, const glm::vec3& from, int look, uint32_t incident,
                      const std::string& what);

    const std::vector<std::unique_ptr<Pedestrian>>& people() const { return m_people; }
    // Obstacles for drivers: everyone standing in or near the road.
    void obstacles(std::vector<TrafficObstacle>& out) const;
    // New this step: people knocked down by cars (for the crime reports),
    // and calls to the police.
    std::vector<Disturbance> takeNewDisturbances();
    std::vector<PoliceCall> takeCalls();
    PedestrianStats stats() const;
    const redline::physics::HumanoidRig& rig(int i) const { return *m_rigs[size_t(i)]; }
    int rigCount() const { return int(m_rigs.size()); }

    int maxPeople = 120;
    float range = 130.0f; // people further than this from the player are removed

    // Pushes people out of the way of someone walking through them (the player).
    void makeWay(const glm::vec3& who, float radius);

    // Fighting: the person with this id (null if gone), their skeleton, and a
    // hit. A bullet always puts someone down; a blow does when it's hard or
    // they're already hurt (else they run). `damage`: 100 is down for good.
    // Returns true if they won't get up.
    Pedestrian* find(uint32_t id);
    const redline::physics::HumanoidRig& rigOf(const Pedestrian& p) const;
    bool hurt(Pedestrian& p, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee);

private:
    void spawnAround(const World& world, const glm::vec3& centre, bool initial);
    void chooseNext(const World& world, Pedestrian& p, const glm::vec3* awayFrom);
    void react(Pedestrian& p, const Disturbance& d, float dist);
    void knockDown(Pedestrian& p, const glm::vec3& velocity, float severity);
    void pose(Pedestrian& p, float dt);
    glm::vec2 target(const World& world, const Pedestrian& p) const;
    float groundY(const World& world, glm::vec2 p) const;

    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<redline::physics::HumanoidRig>> m_rigs;
    std::vector<std::unique_ptr<Pedestrian>> m_people;
    std::vector<Disturbance> m_newDisturbances;
    std::vector<PoliceCall> m_calls;
    std::vector<uint32_t> m_reportedIncidents;
    uint32_t m_nextId = 1;
    uint64_t m_rng = 99;
    bool m_started = false;
    float m_time = 0.0f;
};

} // namespace sandbox
