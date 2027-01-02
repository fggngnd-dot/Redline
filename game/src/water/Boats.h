#pragma once
// Boats (water milestone 2): each one a Jolt rigid body that the water
// holds up and pushes about (BoatHull.h), with an engine, a propeller and
// steering. Pure simulation like CarSystem: nothing here draws.
//
// Every boat has its own hull, weight, balance, power and windage in its
// BoatDesign, so each one floats, rides the waves, accelerates and turns its
// own way. Milestone 2 brings the first, the Big Shoulders 25 centre
// console; milestone 3 adds the rest of the roster.

#include "water/BoatDeck.h"
#include "water/BoatHull.h"

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Body/MassProperties.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::water {

class WaterSystem;

// What the hull is built of: how a bullet goes through it (water milestone 4).
enum class HullMaterial : int {
    Fibreglass, // shatters: a small hole going in, a ragged one coming out
    Aluminium,  // clean holes the size of the round
    Polyethylene, // rotomoulded plastic (a jet ski's hull): the hole half closes behind the round
    Steel,      // a tug's plate: small arms just spark off it
};

struct BoatDesign {
    std::string name;   // "Gannet 21 Dual"
    std::string maker;  // parody yard
    std::string style;  // "centre console"
    // One of vvslov's handed-over models (BoatPacks.h): its pack's slug in assets/vehicles/. Empty: drawn from code
    // (BoatMeshes.h). Drawn from code too where the pack isn't there (a clone without the private storage); the
    // physics' numbers below are the same either way.
    std::string pack;
    HullShape hull;
    // A sailing yacht's fin keel: how far it hangs below the canoe body (m). The physics floats the body (hull above),
    // the keel's lead is in the centre of mass, and the model is drawn that much lower.
    float keel = 0.0f;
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
    // An airboat: the propeller pushes in the air, never leaving the water to race, and the rudders
    // behind it steer in its wash (air, not water). Nothing grips the water sideways but the hull.
    bool airProp = false;
    // Azimuth thrusters (a modern tug): the engines are inboard, but the propellers swing with the helm
    // and push where they point; no rudder.
    bool azimuth = false;
    // A hovercraft: a lift fan blows a cushion of air under a skirt, the craft rides on it over water, mud,
    // ice and land alike. Off the cushion it floats on its raft (or sits on its skids ashore).
    bool hover = false;
    float cushionArea = 0.0f;  // m², the skirt's footprint
    float hoverGap = 0.25f;    // m: how far above the surface the cushion's pressure has leaked away
    float liftFlow = 0.0f;     // m³/s the lift fan blows (it costs momentum drag: the air is brought up to speed)
    // A submarine: main ballast tanks that flood to take her down (and blow with air to bring her up), vertical
    // thrusters to fly her up and down (they hold her depth when let go), a lateral thruster to turn her.
    bool submarine = false;
    float ballastMass = 0.0f;    // kg of water in the main tanks, flooded
    glm::vec3 ballastAt{0.0f};   // hull frame: where it sits (low, in the pontoons: it keeps her upright)
    float verticalThrust = 0.0f; // N, both vertical thrusters together
    float sideThrust = 0.0f;     // N, the lateral thruster
    glm::vec3 sideThrustAt{0.0f};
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
    // Damage (water milestone 4).
    HullMaterial material = HullMaterial::Fibreglass;
    float flotation = 0.0f;   // m³ of closed-cell foam / sealed air chambers inside the hull (level flotation):
                              // swamped, it still floats
    float collar = 0.0f;      // m³ of air in a RIB's inflatable collar (five chambers; shot, a chamber goes soft)
    bool sealed = false;      // a closed hull (jet ski, pontoon tubes, catamaran sponsons): no open cockpit for
                              // a sea to pour over the gunwale; it floods only through holes
    float bilgePump = 0.0f;   // m³/s the bilge pumps move (1100 gph = 0.0012)
    // Looks (BoatMeshes).
    glm::vec3 hullColour{0.93f, 0.93f, 0.91f};
    glm::vec3 stripeColour{0.06f, 0.16f, 0.32f};
    glm::vec3 bottomColour{0.55f, 0.08f, 0.07f};
    glm::vec3 deckColour{0.86f, 0.85f, 0.80f};
    // --- Walking aboard (boats B1): the deck the player stands on, as the collision shape has it ---
    // The open cockpit runs from cockpitAft to cockpitFore (fractions of the length, transom 0 .. stem 1)
    // with its sole at deckY; outside it the hull is decked over at the gunwale.
    float cockpitAft = 0.0f, cockpitFore = 1.0f;
    float liner = 0.07f;                      // the cockpit walls' thickness inside the hull skin
    // Solid things standing on the deck (hull frame, min and max corners): console, leaning post, seats,
    // a cabin. The player walks round them, climbs onto the low ones.
    struct Block {
        glm::vec3 lo{0.0f}, hi{0.0f};
    };
    std::vector<Block> blocks;
    // Where the helmsman ends up standing when they let go of the wheel (hull frame, feet on the sole).
    glm::vec3 standAtHelm{0.0f, 0.0f, 0.0f};  // zero: worked out from helmSeat
    // --- Ground tackle (boats B1) ---
    float anchorMass = 8.0f;                  // kg: a fluke (sand) anchor sized for the boat
    float rodeLength = 45.0f;                 // m of rode in the locker
    float rodeWeight = 9.0f;                  // N/m in water: chain leader and line averaged
};

enum class BoatModel : int {
    WaveWeasel = 0,   // jet ski
    Muskrat14,        // flat tin boat, tiller outboard (since 12-26 vvslov's Marsh Hen 14)
    PaddleDuck,       // canoe
    Largemouth20,     // fishing skiff (since 12-26 vvslov's Heron 17 flats skiff; was a bass boat)
    LazySusan22,      // deck boat (since 12-26 vvslov's Jubilee 22; was a tritoon pontoon)
    BigShoulders25,   // dual console (since 12-26 vvslov's Gannet 21; was a centre console)
    MarineUnitRib,    // RIB (since 12-26 vvslov's Skagen Sentry RIB 85 rescue boat; was the sheriff's)
    Lightning39,      // offshore speed catamaran (since 12-26 vvslov's Sciabola 38)
    GoldCoast42,      // express cruiser
    WaterTaxi,        // Shy Town water taxi
    OreDog,           // harbour tug (since 12-26 vvslov's Skagen Bulwark)
    Brannigan,        // fireboat Cornelius Brannigan
    Stormcrow41,      // offshore race catamaran (vvslov's boats 02)
    // Batch 2 (12-26): the boats you meet along the marinas and docks.
    Breezeway19,      // bowrider (vvslov's boats 02)
    Cormorant23,      // cuddy cabin (boats 02)
    Tideway21,        // bowrider (boats 01)
    Ondina23,         // mahogany lake runabout (boats 01)
    Lanzon25,         // open fishing launch (boats 02)
    Libeccio33,       // limousine tender (boats 02)
    Solenne40,        // cruising sailing yacht, under power (any-kind set)
    Fulgore118,       // 37 m motor yacht (boats 01)
    // Batch 3 (12-26, the any-kind set): the Bulwark tug and the Sentry RIB took the Ore Dog's and the
    // Marine Unit RIB's places above.
    RiverCat31,       // river patrol boat
    GladeRunner17,    // swamp airboat
    SkirlH6,          // passenger hovercraft
    Nautilid3,        // three-seat submarine
    // Batch 4 (01-02, the lake work boats): the Skua 3, Portage 16, Maestrale 42, Crosstown 43 and Cascade 90 took the
    // Wave Weasel's, Paddle Duck's, Gold Coast 42's, water taxi's and fireboat's places above.
    Warden25,         // police RIB
    Kystvagt45,       // coast guard response boat
    Isbjorn28,        // harbour tug
    Riverlight98,     // river tour boat
    Fjordland62,      // car and passenger ferry
    Laker730,         // self-unloading lake freighter
    Count
};
const std::vector<BoatDesign>& boatCatalogue();
// A model's name in saves (its pack's slug, else its name in lower case with dashes: "gold-coast-42"),
// and back (-1: no such boat). Saves keep this, never the catalogue's index.
std::string boatModelKey(int model);
int boatModelByKey(const std::string& key);
// The hull (water mesh of triangles) for each catalogue entry, built once.
const HullModel& boatHull(int model);

struct BoatControls {
    float throttle = 0.0f; // -1 full astern .. +1 full ahead
    float steer = 0.0f;    // -1 full left .. +1 full right
    float dive = 0.0f;     // a submarine's: +1 down (vent the tanks, thrusters down) .. -1 up (thrusters up, blow near the top)
};

// A hole in the hull (hull frame), and how big it is.
struct BoatHole {
    glm::vec3 at{0.0f};
    float area = 0.0f; // m²
};

// The anchor (boats B1): it falls, the rode pays out to about 5:1 of the depth, the chain
// lies along the bottom and holds the boat by its weight (a catenary) and the anchor's set
// in the bottom; pull harder than the bottom holds and it drags.
struct BoatAnchor {
    enum class State : int { Stowed, Falling, Down, Weighing };
    State state = State::Stowed;
    glm::vec3 at{0.0f};        // the anchor (world)
    float rode = 0.0f;         // m paid out
    float scope = 0.0f;        // m it should pay out to (5:1 of the depth plus the bow's height)
    float set = 0.0f;          // 0 lying on the bottom .. 1 dug right in
    float tension = 0.0f;      // N horizontal at the bow (last step)
    float holding = 0.0f;      // N the bottom will take before it drags
    bool dragging = false;
};

// What a round is, for the hole it leaves in a hull.
enum class BoatRound : int { Handgun, Smg, Rifle, Shotgun, Arrow };

struct Boat {
    uint32_t id = 0;
    int model = 0;
    JPH::BodyID body;
    // Near the player, a boat drawn from a handed-over model has its inside to walk in: the model's fixed
    // body as a mesh (cabins, stairs, salons, walls), felt by people only, set onto the boat each step
    // (BoatWalk.cpp). Inside its hull the walker passes through the plain deck shape (body) instead.
    JPH::BodyID walk;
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
    bool coarse = false;       // under way far from the player: cruises on a simple model, no hull sums (see kHullRange)
    bool riding = false;       // tied up or anchored, nobody near: rides the swell on a few samples (see kRideRange)
    // Damage (water milestone 4).
    std::vector<BoatHole> holes;
    float flood = 0.0f;        // m³ of water aboard
    float floodLevel = 0.0f;   // its surface (world y), while there is any
    float capacity = 0.0f;     // m³ it could hold before it pours over the side (last worked out)
    float inflow = 0.0f;       // m³/s coming in right now (holes, over the gunwale, less the pumps)
    float collarLeft = 1.0f;   // share of a RIB's collar still holding air
    int collarChambers = 0x1f; // the five chambers, bit set = still up
    bool engineDrowned = false; // water over the engine: it stops and won't start again
    bool sunk = false;         // gone under: the whole gunwale below the surface
    // Boats B1.
    BoatAnchor anchor;
    // Weights standing on it this step (people on deck: force world, at a point in the hull frame).
    struct Load {
        glm::vec3 force{0.0f}, at{0.0f};
    };
    std::vector<Load> loads;
    bool aground = false;      // the hull is on the bottom (beached)
    bool helmLeft = false;     // the helmsman got up with the engine running (it idles on, wheel as left)
    float cushion = 0.0f;      // a hovercraft's lift fan, how far it is up (0 off .. 1 full)
    float mainBallast = 0.0f;  // a submarine's main tanks: share flooded (0 surfaced .. 1 dived)
    float depth = 0.0f;        // and how far her top is under the surface (m, 0 surfaced)
    float hoverGap = 0.0f;     // and how high the skirt rides over what is under it (m, last step)
    // Teo's: he took the helm of it. Kept (saved) where he leaves it, tied up or at anchor.
    bool owned = false;
    uint32_t uid = 0;          // its number in the save (ids change from run to run)
    glm::vec3 home{0.0f};      // where it was put in the world (a marina slip), and its heading
    float homeYaw = 0.0f;
    // Out of the water on its trailer (water/BoatSeasons.h): the game sets it onto the trailer's bunks each
    // step (Simulation::stepCarriedBoats); no water forces, no gravity of its own. 0: not on one.
    uint32_t carrier = 0;      // the trailer's car id
    glm::vec3 carriedAt{0.0f}; // its hull frame origin in the trailer's car frame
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
    // Picked up and put down somewhere else, at rest (a load putting a boat back where it was left).
    void relocate(Boat& b, const glm::vec3& position, float yaw);

    // Before the physics step: the water's forces, the engine, the wind (m/s, world xz).
    // Boats tied up or at anchor more than kAwakeRange from `focus` (the player) sleep where they are.
    void beforePhysics(WaterSystem& water, glm::vec2 wind, float dt, glm::vec3 focus = glm::vec3(0.0f), bool useFocus = false);
    static constexpr float kAwakeRange = 300.0f;
    // Boats under way further than this from the player skip the hull's water sums (a few
    // ms each at 240 Hz) and cruise on a simple model instead: speed from the throttle,
    // turns from the helm, riding at their waterline. Four traffic boats out on the lake
    // cost ~20-30 ms a step on vvslov's PC (Sunday night playtest's slow motion).
    static constexpr float kHullRange = 350.0f;
    // Boats tied up or at anchor between kRideRange and kAwakeRange from the player just ride the
    // swell: heave, pitch and roll from the sea under the bow, stern and both sides, no hull sums.
    // Seven boats along Navel Pier cost 30 ms a step 250 m away (12-23 playtest); now a few hundredths.
    static constexpr float kRideRange = 60.0f;
    // After it: positions and speeds for drawing and the driver.
    void afterPhysics(float dt);

    // Walking inside (BoatWalk.cpp): the walk meshes of the pack boats within kWalkRange of `p` are made
    // (built off the main thread the first time a model is near) and the ones further off are dropped.
    static constexpr float kWalkRange = 45.0f;
    void prepareWalks(const glm::vec3& p);
    // Is `p` (world) within the model's hull box, grown by `margin`, with its walk mesh in place?
    bool walkInside(const Boat& b, const glm::vec3& p, float margin) const;
    // The collision group a walker's rigid copy takes inside `b`: clear of b's own shape.
    JPH::CollisionGroup riderGroup(const Boat& b) const;
    size_t walkCount() const;

    // The nearest boat whose hull comes within `reach` of `point`.
    Boat* nearest(const glm::vec3& point, float reach);
    Boat* find(JPH::BodyID body);
    Boat* byId(uint32_t id) const;
    // The gunwale grips for climbing aboard from the water (hull frame), per model.
    const std::vector<BoatGrip>& grips(int model);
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
    // Boats B1: let go of the wheel but stay aboard: lines and anchor as they are, engine at idle.
    void standUp(Boat& b);
    // Tied up where it lies (bow and stern lines to its own spot).
    void moor(Boat& b);
    // Onto a trailer's bunks (carrier = the trailer's car id, at = where the hull's origin sits in the trailer's
    // frame) or off them (carrier 0: back to the water's forces and its own weight, where it is).
    void carry(Boat& b, uint32_t carrier, const glm::vec3& at);
    // The anchor: down (it falls to the bottom, the rode pays out) or up (weighed in).
    void dropAnchor(Boat& b);
    void raiseAnchor(Boat& b);
    // The bottom's height under a point (world xz); the game sets it (the terrain). Below it: the lake bed.
    std::function<float(glm::vec2)> seabed;
    // A hovercraft's cushion over land: the ground's height at a point (world xz); unset, it only rides on water.
    std::function<float(glm::vec2)> ground;
    // What the bottom is made of at a point: holding power per kg of anchor (sand ~ 20 N/kg x g; mud
    // less, weed and rock much less). Default: sand shallow, mud deep.
    float holdingPerKg(glm::vec2 xz, float depth) const;
    // Someone standing on the deck: their weight presses down there this step.
    void addLoad(Boat& b, const glm::vec3& force, const glm::vec3& worldPoint);
    // Where the helmsman stands when they get up from the wheel (world).
    glm::vec3 standPosition(const Boat& b) const;

    // --- Damage (water milestone 4) ---
    // A round that struck the boat at `point` (world) flying along `dir`: a hole where it went into
    // the hull and, if it carried on through, a bigger one where it came out (a shot down into the
    // cockpit goes out through the bottom). Below the waterline the water stops a round within a
    // foot or so. Steel takes no holes from small arms. Returns how many holes it made.
    int shoot(Boat& b, const glm::vec3& point, const glm::vec3& dir, BoatRound round, WaterSystem& water);
    // A blast (Simulation::blastAt: radius m, strength as there): holes torn in hulls near it and a shove.
    void blast(const glm::vec3& centre, float radius, float strength);
    // The boat whose hull a point (a bullet's hit) is on, within `reach`.
    Boat* struck(const glm::vec3& point, float reach = 0.25f);
    // Share of the water it can hold that is aboard (0 dry .. 1 full).
    float floodShare(const Boat& b) const { return b.capacity > 0.0f ? std::min(b.flood / b.capacity, 1.0f) : 0.0f; }

private:
    void cruise(Boat& b, const BoatDesign& d, WaterSystem& water, float dt);
    void ride(Boat& b, const BoatDesign& d, WaterSystem& water, float dt);
    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<Boat>> m_boats;
    std::vector<JPH::RefConst<JPH::Shape>> m_shapes; // per model
    std::vector<std::vector<BoatGrip>> m_grips;
    std::vector<JPH::MassProperties> m_mass;         // per model: the solid hull's weight and inertia
    uint32_t m_nextId = 1;
    std::vector<WakeRing> m_wakeRings; // scratch: the rings reaching the boat being worked out
    HydroMemory m_floodScratch;        // scratch for the water inside
    // The water inside: how much comes in this step, where its surface lies, and the push of
    // its weight on the hull (world force, at a point in the hull frame) for the substeps.
    void flooding(Boat& b, const BoatDesign& d, const HullModel& hull, SeaSampler& sea, float dt, glm::vec3& force,
                  glm::vec3& forceAt);
    void addHole(Boat& b, const glm::vec3& at, float area);
    void stepAnchor(Boat& b, WaterSystem& water, float dt);
    // Walking inside: one mesh per model (empty: no pack, or not loaded yet), and the boats' group table
    // (subgroup 0 the boat, 1 a walker inside it: they don't meet).
    std::map<int, std::shared_future<JPH::RefConst<JPH::Shape>>> m_walkShapes;
    JPH::Ref<JPH::GroupFilterTable> m_groups;
    void placeWalk(Boat& b);
    void dropWalk(Boat& b);
};

} // namespace sandbox::water
