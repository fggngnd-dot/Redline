#pragma once
// Aircraft (fleet F6 on): vvslov's handed-over aeroplanes and helicopters, flown by the player and walked through.
//
// An aircraft is one Jolt body (a few convex pieces: fuselage, wings, tail, engines, for hitting things) pushed
// by the flight model (FlightModel.h) every step and held up on the ground by its landing gear: each leg is a
// spring and damper with a tyre at the end (rolling, braking, steering, side grip), found by a ray down the leg.
//
// Walking inside: the cabin's floors, stairs, walls and furniture (the pack's "collide" mesh) are a kinematic
// body that is set onto the aircraft every step, and anyone standing in the cabin is carried along with it by
// exactly the aircraft's own move (CharacterController::shift), so the deck never runs away under them however
// fast it flies. Parked, a set of airstairs stands at the front left door.
//
// Pure simulation: AircraftView draws them.

#include "aircraft/AircraftPacks.h"
#include "aircraft/FlightModel.h"
#include "aircraft/FlightAssist.h"
#include "aircraft/Pilot.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::aircraft {

enum class AircraftKind { Airliner, Jet, LightPlane, Warbird, Helicopter, Airship };

struct AircraftDesign {
    std::string slug;    // pack folder (Redline-Vehicles)
    std::string name;    // "Kestren Aerospace Solstice"
    std::string maker, model;
    AircraftKind kind = AircraftKind::Airliner;
    int year = 0;
    const FlightSpec* flight = nullptr;
    // The landing gear legs: the wheel axle's centre at rest (aircraft frame), and how stiff each leg is.
    struct Leg {
        std::string piece;      // the leg's piece (it folds away)
        std::string wheels;     // the wheels' piece(s) prefix (spun as it rolls)
        glm::vec3 axle{0.0f};   // centre of the wheels at rest
        float radius = 0.6f;
        float travel = 0.45f;   // m of compression to the stop
        float share = 0.25f;    // of the weight it carries at rest
        bool steers = false;    // the nose leg
        bool brakes = true;
        bool skid = false;      // a helicopter's skid (a point of one): no wheel, it slides on the ground like a
                                // braked tyre would, always
        bool stays = false;     // down whatever the gear does (the skid and tail wheel under a dropped trolley)
    };
    std::vector<Leg> legs;
    std::string door = "door_L1";      // the boarding door (front left)
    std::vector<std::string> doorsWith; // other pieces that open with it (a cockpit's sliding window)
    std::vector<std::string> dropped;   // pieces (and theirs) drawn only while the dropping gear is on (FlightSpec::dropsGear)
    std::vector<std::string> leftBehind; // pieces that stay where it last stood (the flyer's launch rail)
    glm::vec3 doorSill{0.0f};          // where you step in (aircraft frame, on the floor just inside)
    glm::vec3 doorOutside{0.0f};       // the top of the airstairs (aircraft frame); without airstairs: where you
                                       // stand on the ground to climb aboard (the door's own steps)
    float doorWidth = 1.1f;
    float doorHeight = 1.85f;          // the opening, sill to head (m)
    float doorFace = 0.0f;             // the skin's outer face at the door (aircraft frame x); 0: the sill + 0.55
    bool airstairs = true;             // a stair truck comes to the door when it's parked (the airliners)
    bool ladder = false;               // a cabin you walk in, boarded by its door's own ladder or steps (no stair
                                       // truck reaches it): F at doorOutside climbs up onto doorSill, F by the sill
                                       // inside climbs back down
    // The seats at the controls (the pack's seat points).
    std::string captainSeat = "seat_captain", firstOfficerSeat = "seat_first_officer";
    float seatReach = 1.1f;            // how near a seat F sits you in it (m, across the floor). (More where the
                                       // seats are reached over something: the bomber's pilots past the console
                                       // their navigators face.)
    std::string proneSeat;             // a seat you lie in face down (the 1903 flyer's hip cradle)
    // Where a cabin you can't stand up in is (aircraft frame): there you hear it from inside. (A cabin you walk
    // in has its own box in the pack.)
    glm::vec3 insideLo{0.0f}, insideHi{0.0f};
    // The hull for hitting things, a few convex pieces close to the outside (aircraft frame). Empty: the
    // airliner's own (hullShape).
    struct HullPart {
        enum class Kind { Box, Capsule } kind = Kind::Box;
        glm::vec3 a{0.0f}, b{0.0f};    // box: centre and half size; capsule: the ends of its axis
        float r0 = 0.5f, r1 = 0.5f;    // capsule: radius at a and at b (a tapered one when they differ)
        float yaw = 0.0f;              // box: turned about the aircraft's up (+ the leading edge forward on +X)
    };
    std::vector<HullPart> hull;
};

const std::vector<AircraftDesign>& aircraftCatalogue();
int findAircraft(const std::string& slugOrName);
// Is the model's pack here (and so may be spawned)?
bool aircraftAvailable(int model);

struct Aircraft {
    uint32_t id = 0;
    int model = 0;
    JPH::BodyID body;
    glm::vec3 position{0.0f};    // aircraft-frame origin (world)
    glm::quat rotation{1, 0, 0, 0};
    // Where it last stood still on its wheels (what it leaves behind there, the flyer's launch rail, stays put).
    glm::vec3 stoodAt{0.0f};
    glm::quat stoodRotation{1, 0, 0, 0};
    bool stood = false;
    glm::vec3 previousPosition{0.0f};
    glm::quat previousRotation{1, 0, 0, 0};
    glm::vec3 velocity{0.0f}, angularVelocity{0.0f}; // of the centre of mass (world)
    // Placed flying: the wind it was given its airspeed in, matched again on its first step (the weather may
    // only settle then: on the PC the Solstice started 5 deg sideslipped and swung 7 deg before any key).
    glm::vec3 spawnWind{0.0f};
    bool fitWind = false;
    glm::vec3 airWind{0.0f}; // the wind it flies in (the weather's, eased)
    bool airWindSet = false;
    FlightState state;
    FlightInput input;          // what the pilot (the player) asks this step
    bool piloted = false;       // the player at the controls
    FlightAssist assist;        // what the player's keys do at its controls (FlightAssist.h)
    Pilot pilot;                // the crew's pilot, flying it while the player isn't (fleet A2, Pilot.h)
    // Gear.
    struct LegState {
        float compression = 0.0f;  // m
        float wheelAngle = 0.0f;   // radians turned
        float wheelSpeed = 0.0f;   // rad/s
        bool touching = false;
        glm::vec3 contact{0.0f};   // world
        bool held = false;         // braked to a standstill: the tyre's patch is held where it stopped
        glm::vec3 holdAt{0.0f};    // (world)
    };
    std::vector<LegState> legs;
    // The boarding door 0 shut .. 1 open, and whether it's wanted open.
    float door = 0.0f;
    bool doorWanted = false;
    // The cabin you walk in, and the airstairs.
    JPH::BodyID cabin, doorBlock, stairs;
    bool cabinReady = false;
    float stairsAt = 0.0f;       // 0 away .. 1 up against the door
    // The lounge's party: the beat (s), the mirror ball's turn (radians).
    float partyTime = 0.0f, mirrorBall = 0.0f;
    bool partyOn = true;
    // Crashed: torn apart, burning (no more flying).
    bool wrecked = false;
    // An airship parked at its mooring mast: the nose held in the mast's cup (world), free to swing round it.
    bool moored = false;
    glm::vec3 mast{0.0f};
    float wreckedAt = -1.0f;
    std::string wreckedBy;         // what brought it down (for the log and the message)
    bool wreckSeen = false;        // the game has dealt with whoever was aboard
    glm::vec3 lastVelocity{0.0f};  // the step before (a crash is a sudden stop)
    bool lastKnown = false;        // (not on its first step: placed already moving)
    float sinceGround = 0.0f;   // seconds airborne
    float touchdownSink = 0.0f; // the last touchdown's sink rate (m/s)
    // The snow lying on it, as a share of the ground's: it settles while it stands parked and blows off once it
    // is going faster than a fast taxi (gone a few seconds into the take-off run).
    float snowLoad = 1.0f;
    float maxG = 1.0f;          // the most load factor felt lately
    // The stand it last taxied in to on a flight plan (FlightPlan::arrivalStand); empty until it has.
    std::string arrivedAt;
    // Damage (AircraftSystem::blast, bulletHit): the airframe's, 0 .. 1 (at 1 it goes up, in the air or on the
    // ground), and what has been torn off it: rotor blades, tail rotors, propellers (by piece name; every piece
    // under one goes with it). Torn off, a piece flies on its own (AircraftSystem::debris) and pulls no more.
    float damage = 0.0f;
    float rotorDamage = 0.0f, tailDamage = 0.0f; // the main rotor's and the tail rotor's (or the propellers')
    std::vector<std::string> lost;
    bool impacted = false;       // a wreck that has hit the ground (gone up in the air, it goes up again there)
    bool hasLost(const std::string& piece) const;

    glm::mat4 transform() const;
    glm::vec3 toWorld(const glm::vec3& local) const { return position + rotation * local; }
    glm::vec3 toLocal(const glm::vec3& world) const { return glm::inverse(rotation) * (world - position); }
    float speed() const;        // ground speed (m/s)
};

class AircraftSystem {
public:
    explicit AircraftSystem(redline::physics::PhysicsWorld& physics);
    ~AircraftSystem();
    AircraftSystem(const AircraftSystem&) = delete;
    AircraftSystem& operator=(const AircraftSystem&) = delete;

    // Ground height under a point, for the gear and placing (the static world first, then the terrain).
    std::function<float(float x, float z)> groundHeight;
    // The wind (world, m/s) where an aircraft is.
    std::function<glm::vec3(const glm::vec3&)> windAt;

    // Parked on its wheels with the aircraft's ground point (under the origin) at `ground`, nose toward `yaw`
    // (radians, 0 = +Z). Null if the model's pack isn't here.
    Aircraft* spawnParked(int model, const glm::vec3& ground, float yaw);
    // In the air at `position` (the origin), level, at `speed` (m/s) along the nose, gear up, flaps up.
    Aircraft* spawnFlying(int model, const glm::vec3& position, float yaw, float speed);
    void remove(uint32_t id);
    void clear();

    // Damage. A blast (Simulation::blastAt: radius m, strength as there) and a bullet's hit (the game's damage
    // figure, a rifle's 28): an aircraft takes far less than a car (its toughness goes with its size), its rotor
    // blades and propellers tear off when hit hard or near, and at full damage it goes up (destroy).
    void blast(const glm::vec3& centre, float radius, float strength);
    void bulletHit(const glm::vec3& point, float damage);
    // It goes up: a big fuel explosion (and more along the wings a moment later), torn apart, burning; whatever
    // still turns flies off.
    void destroy(Aircraft& a, const std::string& by);
    // The explosions due (Simulation::blastAt), taken once.
    struct Boom {
        glm::vec3 at{0.0f};
        float radius = 10.0f, strength = 16.0f, when = 0.0f;
    };
    std::vector<Boom> takeBooms();
    // A piece torn off and flying on its own (or lying where it came down): drawn from its aircraft's model.
    struct Debris {
        uint32_t aircraft = 0;
        int model = 0;
        int piece = -1;            // into its AirPackInfo::pieces (it and the pieces under it)
        glm::vec3 pivot{0.0f};     // the piece's pivot in its model (aircraft frame)
        glm::vec3 centre{0.0f}, velocity{0.0f}; // the pivot (world) and its velocity
        glm::quat rotation{1, 0, 0, 0};          // vertex (model frame, about the pivot) to world
        glm::vec3 spin{0.0f};      // rad/s (world)
        float born = 0.0f;
        bool lying = false;
    };
    const std::vector<Debris>& debris() const { return m_debris; }
    // Pieces that tear off: rotor blades, tail rotors, propellers.
    static bool tearsOff(const std::string& piece);

    // The boarding door in the world, for a jet bridge or a stair truck: the middle of the sill at the skin's
    // outer face, which way is out of the door (level, unit), the opening's size, and whether it's open.
    struct DoorAt {
        glm::vec3 sill{0.0f};
        glm::vec3 outward{1.0f, 0.0f, 0.0f};
        float width = 0.0f, height = 0.0f;
        float sillAboveGround = 0.0f; // parked on its wheels (m)
        bool ownStairs = false;       // a door with its own steps (the business jet's): no bridge
        bool open = false;
    };
    DoorAt doorWorld(const Aircraft& a) const;
    // Where the aircraft's origin goes for its nose wheel's axle to stand on `noseWheel` (world x, z), heading
    // along `facing` (x, z): Simulation::parkAtStand parks it there.
    glm::vec2 originForNoseWheel(int model, glm::vec2 noseWheel, glm::vec2 facing) const;
    // Each aircraft that has just taxied in to its plan's arrival stand (once each).
    struct Arrival {
        uint32_t aircraft = 0;
        std::string stand;
    };
    std::vector<Arrival> takeArrivals() { return std::exchange(m_arrivals, {}); }

    void beforePhysics(float dt, float time);
    // After the physics step: reads the bodies back, sets each cabin onto its aircraft and returns, per aircraft
    // that moved, the move (world -> world) for anyone standing in its cabin (Simulation carries the player).
    struct Carry {
        uint32_t aircraft = 0;
        glm::mat4 move{1.0f};
        float yaw = 0.0f;
    };
    std::vector<Carry> afterPhysics(float dt);

    const std::vector<std::unique_ptr<Aircraft>>& aircraft() const { return m_aircraft; }
    Aircraft* find(uint32_t id);
    const Aircraft* find(uint32_t id) const;
    const AircraftDesign& design(const Aircraft& a) const { return aircraftCatalogue()[size_t(a.model)]; }
    const AirPackInfo* info(const Aircraft& a) const;
    // Which aircraft's cabin (or airstairs) this body is (0: none).
    uint32_t cabinOf(JPH::BodyID body) const;
    bool isHull(JPH::BodyID body) const;
    // Inside the cabin's walkable box? (aircraft frame point)
    bool insideCabin(const Aircraft& a, const glm::vec3& world, float margin = 0.0f) const;
    // Inside its fuselage, where its cabin is heard from: the cabin you walk in, or the seats of a small one.
    bool insideHull(const Aircraft& a, const glm::vec3& world, float margin = 0.0f) const;
    // Under its roof, out of the weather: inside the hull, or on an upper deck over the walkable box (the
    // Solstice's lounge and flight deck sit ~4 m up, over the main cabin's 5 m top). No rain, cloud or fog in here.
    bool sheltered(const Aircraft& a, const glm::vec3& world) const;
    // Can you walk about inside (it has a cabin to stand in), or only sit in its seats?
    bool walkable(const Aircraft& a) const;
    // The best seat to ride in as a passenger (the lounge, first class, or any seat away from the controls).
    std::string passengerSeat(const Aircraft& a) const;
    // A seat's eye point (world) by its point name ("seat_captain"), and where its occupant's hips go.
    glm::vec3 seatEye(const Aircraft& a, const std::string& seat) const;
    // Which way a seat faces, as a turn about the aircraft's up axis from its nose: from the measured table for seats
    // that face across or aft (Aircraft.cpp), else aft for club seats and any named "facing_back", else forward.
    float seatYaw(const Aircraft& a, const std::string& seat) const;
    // The seated body's rotation: the aircraft's, turned to the seat's facing.
    glm::quat seatRotation(const Aircraft& a, const std::string& seat) const;
    glm::vec3 seatHips(const Aircraft& a, const std::string& seat) const;
    // The nearest aircraft whose door (outside, at the top of the stairs, or inside by it) is within reach.
    // Cabin collision being built (a worker thread) for any aircraft near `p`.
    void prepareCabins(const glm::vec3& p);
    // This one's cabin there now (waits for its build if it must). False if it has none.
    bool ensureCabin(Aircraft& a);
    // How far along from..to (0..1) a ray gets before it meets this aircraft's cabin walls (1: clear, or no
    // cabin built). Hits their backs too: for a camera inside the cabin.
    float cabinRay(const Aircraft& a, const glm::vec3& from, const glm::vec3& to) const;
    // The same for a cabin you can't stand up in (the design's inside box): how far along from..to stays inside
    // it, 0..1 (1 when from is outside it).
    float insideRay(const Aircraft& a, const glm::vec3& from, const glm::vec3& to) const;
    // Where the airstairs stand (their frame: +X away from the door, +Y up, origin on the sill), and how far
    // they're there (0 gone .. 1 against the door). Their rise: the sill's height over the ground.
    float stairs(const Aircraft& a, glm::vec3& at, glm::quat& q) const;
    static constexpr float kStairRise = 4.8f, kStairWidth = 1.5f, kStairPlatform = 1.4f, kStairStep = 0.19f, kStairTread = 0.28f;
    // The collision group for whoever rides inside it (the walking capsule's rigid copy): clear of its hull.
    JPH::CollisionGroup riderGroup(const Aircraft& a) const;
    static JPH::GroupFilterTable* groupTable();
    // Every leg's position (world) and how much it's down (0 up .. 1 down) for the view.
    float legDown(const Aircraft& a) const { return a.state.gear; }

private:
    std::vector<Arrival> m_arrivals;
    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<Aircraft>> m_aircraft;
    float m_time = 0.0f;
    std::vector<Debris> m_debris;
    std::vector<Boom> m_booms;
    void tearOff(Aircraft& a, size_t piece, const glm::vec3& kick);
    void stepDebris(float dt);
    void stepDamageState(Aircraft& a);
    uint32_t m_nextId = 1;
    struct CabinShape {
        int model = -1;
        std::shared_future<JPH::RefConst<JPH::Shape>> shape;
    };
    std::vector<CabinShape> m_cabinShapes;
    JPH::RefConst<JPH::Shape> m_stairShape, m_doorShape;

    Aircraft* add(int model, const glm::vec3& position, const glm::quat& rotation, const glm::vec3& velocity);
    JPH::RefConst<JPH::Shape> hullShape(const AircraftDesign& d, const AirPackInfo& info);
    std::shared_future<JPH::RefConst<JPH::Shape>> cabinShape(int model);
    void stepGear(Aircraft& a, const AircraftDesign& d, float dt);
    void placeCabin(Aircraft& a);
    void placeStairs(Aircraft& a, float dt);
};

} // namespace sandbox::aircraft
