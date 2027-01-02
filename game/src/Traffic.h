#pragma once
// Traffic: cars that drive themselves around the street grid. They keep to
// their lane, stop at red lights and stop signs, turn at junctions, keep
// their distance, give way to oncoming traffic when turning left, stop for
// people in the road, honk at whoever is in the way, swerve and brake hard
// when the player comes at them, and now and then a distracted driver
// rear-ends someone.
//
// Near the player every traffic car is a real physics car (the same ones
// you drive: Cars.h), steered by an AI "driver" through the pedals and the
// wheel, so it handles, crashes and dents like any other car. Further away,
// where there is no collision to drive on, cars are "ghosts": moved along
// their lane by the same rules without physics, and turned back into
// physics cars as the player comes near. Pure simulation: nothing here
// draws or plays sound.

#include "Cars.h"
#include "Streets.h"
#include "World.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace sandbox {

// Something a driver must not hit: a car, a person, the player.
struct TrafficObstacle {
    glm::vec2 position{0.0f};
    glm::vec2 velocity{0.0f};
    glm::vec2 forward{0.0f, 1.0f}; // which way it faces
    float halfLength = 0.4f, halfWidth = 0.4f;
    bool person = false;
    bool player = false;   // the player, or the player's car
    uint32_t carId = 0;    // a car's id (so a car doesn't see itself)
    bool siren = false;          // an emergency vehicle on lights and siren: pull over
    bool serviceDriving = false; // an emergency vehicle on its way somewhere (people step out of its way)
    bool parkedService = false;  // an emergency vehicle stopped at a scene: drive around it
    bool stalled = false;        // a wreck or abandoned car standing in the road: drive around it
    bool burning = false;        // a car on fire: ordinary drivers stop well back or go wide round it (its heat, and
                                 // it may go up); emergency vehicles still drive up to it
};

// A car at `pos` facing `fwd` (half sizes `halfLength`, `halfWidth`) squeezing past a jam: is `seen`
// close in front of it, in its way (within 9 m of its nose)? A physics car slows to a walk then.
bool closeInFront(glm::vec2 pos, glm::vec2 fwd, float halfLength, float halfWidth, const TrafficObstacle& seen);

// The quickest way to one junction from every other junction on the island
// (Dijkstra over the street grid, by drive time at the speed limits), so
// emergency vehicles take a real route from their station rather than just
// turning toward the scene at each junction. Per junction and per way out of
// it, since drivers can't make U-turns: they go round the block.
struct RouteField {
    int target = 0;                 // the junction it leads to (lx + lz * side)
    int side = 0;                   // junctions per side
    std::vector<float> seconds;     // drive time leaving each junction each way (1e30: no way there)
    float at(int lx, int lz, Heading h) const
    {
        if (lx < 0 || lz < 0 || lx >= side || lz >= side)
            return 1e30f;
        return seconds[size_t(lx + lz * side) * 4 + size_t(h)];
    }
    float at(int lx, int lz) const
    {
        float best = 1e30f;
        for (int h = 0; h < 4; ++h)
            best = std::min(best, at(lx, lz, Heading(h)));
        return (lx + lz * side == target) ? 0.0f : best;
    }
};

struct HornEvent {
    glm::vec3 position{0.0f};
    float seconds = 0.5f;
    float pitch = 1.0f;
};

struct TrafficAgent {
    enum class Mode { Driving, Crashed, Abandoned };

    uint32_t id = 0;
    int model = 0;
    uint32_t paint = 0;
    uint32_t driverSeed = 0;      // who is at the wheel (for when they get out)
    Car* car = nullptr;           // the physics car, while near the player; nullptr = a ghost
    Mode mode = Mode::Driving;

    // Route: driving away from junction (lx, lz) along `heading`, then turning to `next`.
    int lx = 0, lz = 0;
    Heading heading = Heading::PosX;
    Heading next = Heading::PosX;
    bool deadEnd = false;
    RoadKind road = RoadKind::Street;
    std::vector<glm::vec2> path;  // this road's lane, then the turn through the next junction
    std::vector<float> pathS;     // distance along the path at each point
    float s = 0.0f;               // where the car's centre is along the path

    // Where it is (for ghosts, set by the traffic code; for physics cars, read back).
    glm::vec3 position{0.0f}, previousPosition{0.0f};
    float yaw = 0.0f, previousYaw = 0.0f;  // radians (0 = +Z)
    float speed = 0.0f;                    // m/s along the path
    bool braking = false;

    // The driver.
    float speedFactor = 1.0f;     // how close to the limit they drive
    float gap = 2.2f;             // metres they leave to the car ahead when stopped
    float distraction = 0.0f;     // > 0: looking at their phone (not watching the car ahead)
    float gawkFor = 0.0f;         // seconds left staring at something (TrafficSystem::spectacle)
    uint32_t gawkedAt = 0;        // ... which one: nobody stops twice for the same thing
    float stoppedAt = 0.0f;       // seconds stopped at the stop line (all-way stops)
    float blockedTime = 0.0f;     // seconds held up by someone who isn't moving
    float wedgedTime = 0.0f;      // an emergency vehicle not moving with nothing in its way (stuck after a crash)
    float crawlTime = 0.0f;       // seconds an emergency vehicle has crept along behind a slow car
    float stillTime = 0.0f;       // seconds an emergency vehicle on its way has hardly moved (whatever the reason)
    float hornCooldown = 0.0f;
    float swerve = 0.0f;          // metres to the side, dodging (decays)
    float lostTime = 0.0f;        // seconds off its route (after a crash)
    float modeTime = 0.0f;
    float lastDamage = 0.0f;

    float halfLength = 2.3f, halfWidth = 0.95f;

    // The emergency services (services/Services.h): a vehicle sent somewhere
    // instead of wandering. It picks the turn at each junction that takes it
    // closest, and on lights and siren drives faster, goes through red lights
    // (carefully) and gets everyone else to pull over.
    struct Orders {
        bool active = false;          // drive to `destination` (otherwise wander like everyone else)
        glm::vec2 destination{0.0f};
        bool siren = false;
        bool chase = false;           // after a moving target: straight at it once close
        glm::vec2 targetVelocity{0.0f};
        float pullOver = 1.4f;        // how far right of the lane to stop (toward the kerb)
        float stopShort = 0.0f;       // stop this far before the destination (not on top of a patient)
        // Chasing with a plan (services/PursuitTactics): steer for this point at this speed.
        bool steer = false;
        glm::vec2 steerAt{0.0f};
        float steerSpeed = 0.0f;
        // Park right here, facing this way, whatever the lane (a roadblock): `hold` goes on once it's there.
        bool parkAcross = false;
        glm::vec2 parkAt{0.0f};
        float parkYaw = 0.0f;
        float speedCap = 0.0f;        // > 0: never faster than this (m/s): a street sweeper brushing the kerb, a garbage truck between stops
    };
    Orders orders;
    uint32_t unit = 0;      // 0: everyday traffic
    bool arrived = false;   // stopped at the destination
    bool hold = false;      // parked where it is (engine running, handbrake on)
    bool lightsOn = false;  // emergency lights flashing (drawn by the game)
    bool stopArm = false;   // a school bus stopped with its stop arm out: traffic waits behind it, nobody goes round
    float overtake = 0.0f;  // seconds left going round something in the lane (on the wrong side)
    // What it last stopped for (logged when a bus is held up): 0 nothing, 1 a light or stop line, 2 the car `waitOn`, 3 a person, 4 the player, 5 a threat.
    int waitWhy = 0;
    uint32_t waitOn = 0;
    float lastReplan = 0.0f;
    bool vanish = false;    // in an emergency vehicle's way, deadlocked: quietly taken off the road
    bool chauffeur = false; // Teo's vehicle, a driver at its wheel while he walks about inside (adopt): always a physics car
    float sirenWait = 0.0f; // seconds an emergency vehicle has been stuck behind us (then we clear the way)
    float noseIn = 0.0f;    // seconds a chasing car has pushed against something without moving
    float backUp = 0.0f;    // seconds left of reversing out of it (a three-point turn)
    bool workingFree = false; // backing off a car that won't move, to go round it once clear
    float stuckTime = 0.0f;   // seconds standing still in traffic (not parked, not at its destination)
    int backOffs = 0;         // tries at backing off and going round since it last really got going (two, then it waits)
    int backOffWaits = 0;     // looks that found no room yet (a car passing beside, one close behind): it looks again
    float squeeze = 0.0f;   // seconds left of a gridlocked emergency ghost slipping past other ghosts
    std::shared_ptr<const RouteField> route; // emergency vehicles: the way to their destination
};

struct TrafficStats {
    int physics = 0, ghosts = 0;
    int stoppedAtLights = 0;
    int crashes = 0;      // fender-benders so far
    int redLightRuns = 0; // should stay 0
};

class TrafficSystem {

public:
    TrafficSystem(redline::physics::PhysicsWorld& physics, CarSystem& cars, const std::vector<CarModelData>& models);
    ~TrafficSystem();

    void clear();
    // Before the physics step: decide what every driver does. `centre` is
    // the player (traffic lives around them), `obstacles` everything else
    // drivers must not hit (people, the player). `time`: game seconds (for the lights).
    void beforePhysics(const World& world, const glm::vec3& centre, const std::vector<TrafficObstacle>& people,
                       float time, float dt);
    // After it: read back the physics cars.
    void afterPhysics();

    const std::vector<std::unique_ptr<TrafficAgent>>& agents() const { return m_agents; }
    // The ghost car (drawn, but with no physics body: further out than physicsRange, or waiting for room or for
    // the road's collision to load) that a ray meets first within `range`, as its body box: its agent id (0 =
    // none), how far along, and the box face's outward normal. Bullets and rockets test these too, so they
    // don't fly through a car that's there on screen (playtest 01-02: a rocket through a bus).
    uint32_t raycastGhost(const glm::vec3& from, const glm::vec3& dir, float range, float& distance, glm::vec3& normal) const;
    // Make that ghost a physics car now (it was hit): the car, or null if it can't be one yet (no ground under it).
    Car* makeSolid(uint32_t agentId);
    // The player took this car (carjacking): it stops being traffic.
    void release(const Car* car);
    // A driver takes this car's wheel (Teo's RV while he walks about inside it, vehicles/WalkIn.h): it joins the
    // nearest road the way it faces and drives on like traffic, never turned into a ghost, until release().
    // nullptr when there's no road under it.
    TrafficAgent* adopt(const World& world, Car& car);
    TrafficAgent* agentFor(const Car* car);
    std::vector<HornEvent> takeHorns();

    // Emergency vehicles. spawnService puts one on the road nearest `near`,
    // heading off toward `toward`; it stays (wherever the player is) until removed.
    TrafficAgent* spawnService(const World& world, int model, uint32_t paint, glm::vec2 near, glm::vec2 toward, uint32_t unit);
    TrafficAgent* findAgent(uint32_t id);
    const TrafficAgent* findAgent(uint32_t id) const { return const_cast<TrafficSystem*>(this)->findAgent(id); }
    void removeAgent(uint32_t id);
    // Held up behind `a`'s blocker for good: the line in front ends in a car going nowhere, or loops back
    // (cars waiting on each other). Not a queue at a light, or for someone in the road.
    bool deadlocked(const TrafficAgent& a, const char** why = nullptr) const;
    // New orders take effect at once (the turn at the next junction is picked again).
    // planned: follow the quickest route even when close (otherwise only beyond 250 m;
    // nearer, it just turns toward the destination at each junction).
    void setDestination(const World& world, TrafficAgent& a, glm::vec2 destination, bool planned = false);
    // The quickest routes to the junction nearest `destination` (worked out once, then cached).
    std::shared_ptr<const RouteField> routeTo(const World& world, glm::vec2 destination);
    // Drive time (seconds, at the speed limits) from `from` to `to` by road; 1e30 if there's no way.
    float driveTime(const World& world, glm::vec2 from, glm::vec2 to);
    // ... for a car on the road, from where it is and the way it's facing: nobody turns round in the street.
    float driveTime(const World& world, const TrafficAgent& a, glm::vec2 to);
    TrafficStats stats() const { return m_stats; }

    // How much grip the road has at a place (1 dry, ~0.3 packed snow, ~0.1 ice):
    // drivers slow down and brake gently on a slippery road. Empty: always dry.
    std::function<float(glm::vec2)> gripAt;

    // Something nobody drives past: a car in the air. Those near it slow to a crawl or stop dead
    // and stare, then drive on. Set again every step it's there (id 0: nothing).
    struct Spectacle {
        uint32_t id = 0;
        glm::vec3 at{0.0f};
        float radius = 0.0f;
        bool alarming = false; // before anyone had seen such a thing: most stop
    };
    Spectacle spectacle;
    int gawkers() const { return m_gawkers; } // drivers who have stopped or slowed for one so far

    // How many cars there should be around a point at most (scaled by how busy the streets are).
    int maxCars = 110;
    float ghostRange = 400.0f;    // ghosts further than this from the player are removed
    float physicsRange = 105.0f;  // ghosts nearer than this become physics cars
    float ghostAgainRange = 150.0f; // physics cars further than this go back to being ghosts

private:
    bool startRoute(const World& world, TrafficAgent& a, int lx, int lz, Heading h, uint32_t seed);
    void buildPath(const World& world, TrafficAgent& a);
    bool advanceRoute(const World& world, TrafficAgent& a, uint32_t seed);
    Heading bestTurn(const World& world, const TrafficAgent& a, int nx, int nz, bool& deadEnd) const;
    void rejoin(const World& world, TrafficAgent& a); // back onto the nearest road after leaving it
    glm::vec2 pointAt(const TrafficAgent& a, float s, glm::vec2* tangent = nullptr) const;
    float project(const TrafficAgent& a, glm::vec2 p, float s0, float s1, float& lateral) const;
    void spawnAround(const World& world, const glm::vec3& centre, bool initial);
    void drive(const World& world, TrafficAgent& a, const std::vector<TrafficObstacle>& obstacles, float time, float dt);
    void makePhysical(TrafficAgent& a);
    bool solidAhead(const TrafficAgent& a) const;
    void makeGhost(TrafficAgent& a);

    redline::physics::PhysicsWorld& m_physics;
    CarSystem& m_cars;
    const std::vector<CarModelData>& m_models;
    std::vector<std::unique_ptr<TrafficAgent>> m_agents;
    std::vector<TrafficObstacle> m_obstacles;
    std::vector<HornEvent> m_horns;
    TrafficStats m_stats;
    int m_gawkers = 0;
    uint32_t m_nextId = 1;
    uint32_t m_rng = 12345;
    bool m_started = false;
    glm::vec3 m_centre{0.0f};
    std::vector<std::shared_ptr<const RouteField>> m_routes; // most recently used first
};

} // namespace sandbox
