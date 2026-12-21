#pragma once
// The emergency services of Kaskaw: police, ambulances and the fire
// department, dispatched from their stations (Stations.h) when somebody
// calls it in.
//
//   * Police come only after a call (or when an officer sees a crime for
//     themselves). They drive in from the nearest station, on lights and
//     siren for anything serious, so the response time depends on how far
//     away it is. At the scene officers get out, investigate, talk to
//     witnesses and search around where the suspect was last seen, working
//     from the caller's description (WantedLevel): they have to see you, and
//     recognise you, to come after you. Then they chase (on foot or in the
//     car), arrest you if you give up, and shoot back if you're armed and
//     dangerous.
//   * Ambulances and fire engines don't charge into a gunfight: while the
//     scene isn't safe they stage a block or two back and wait. Then the
//     paramedics treat the injured, put them on a stretcher, load them up
//     and drive them to the nearest hospital; firefighters put out burning
//     cars.
//
// Pure simulation (no drawing): the vehicles are traffic agents with orders
// (Traffic.h), the crews are pedestrians with roles (Pedestrians.h).

#include "Stations.h"
#include "RadioEditor.h"
#include "RadioScript.h"
#include "K9.h"
#include "TrafficLaw.h"
#include "Wanted.h"

#include "../Cars.h"
#include "../Pedestrians.h"
#include "../Traffic.h"
#include "PursuitTactics.h"
#include "AirSupport.h"
#include "../ai/CombatBrain.h"
#include "../ai/SearchMap.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {

// What the services need to know about the player this step.
struct PlayerStatus {
    glm::vec3 feet{0.0f};
    glm::vec3 chest{0.0f};
    glm::vec3 velocity{0.0f};
    bool onFoot = true;      // standing, walking or running (not in a car, not lying down)
    bool down = false;       // ragdoll or getting up
    const Car* car = nullptr;
    bool weaponOut = false;
    bool aiming = false;
    glm::vec3 aimDirection{0.0f, 0.0f, 1.0f};
    bool fired = false;      // a shot this step
    SuspectDescription description; // what they look like right now
    bool inWater = false;    // wading (leaves no scent)
    glm::vec2 wind{1.5f, 0.5f}; // where the wind blows toward (m/s), for the dogs
    // Stealth (stealth/): how much the player stands out (light, crouching,
    // moving; 1 = plainly visible) and whether they're out of sight in a hiding place.
    float visibility = 1.0f;
    bool hidden = false;
    // Traffic law (TrafficLaw.h): what the player's driving broke this step,
    // and what an officer at the window would find.
    std::vector<law::Happened> offences;
    bool carOwned = false;     // the car is Teo's own (registered to him: a warrant shows on its plate)
    float daylight = 1.0f;     // 1 day .. 0 night
    bool darkCar = false;      // driving at night with the headlights off (hard to see)
    float intoxication = 0.0f; // 0 sober .. 1 very drunk or high (DUI from 0.35)
    bool drugs = false;        // Rush, Haze or Vial No. 9 in the pockets
    bool gunInCar = false;     // a gun in hand at the wheel
};

struct CarFire {
    uint32_t carId = 0;
    glm::vec3 position{0.0f};
    float intensity = 0.0f;  // 0 just smoking .. 1 fully ablaze
    float smoulder = 0.0f;   // seconds of smoke before it catches (and after it's out)
    float burning = 0.0f;    // seconds alight
    bool out = false;        // put out (still smoking for a while)
    bool reported = false;
    bool exploded = false;
    float hosedAt = -1e9f;   // game time water was last on it (cools the tank: it won't go up)
    float sinceStart = 0.0f;
};

// A building on fire (destruction/BuildingFire), as the fire department sees
// it: the game hands these over every step (setStructureFires).
struct StructureFire {
    uint32_t id = 0;            // stable for the building
    glm::vec3 position{0.0f};   // the building's middle, at the ground
    glm::vec3 hottest{0.0f};    // the worst room (where the water goes)
    glm::vec2 halfSize{5.0f};   // its footprint
    int alarm = 0;              // 0 nothing showing yet; 1 still, 2 still and box, 3 2-11, 4 3-11
    int roomsAlight = 0;
    int floors = 1;
    bool burning = false;
    bool house = true;
    bool smokeAlarm = false;    // its alarms are going (a neighbour calls it in)
    // Not a house or apartment building: what it is, for the 911 call and the
    // dispatcher (e.g. "a gas station"). Seen at once, so no alarm needed.
    std::string place;
};

// A crew's hose on a building fire this step (the game cools that room).
struct HoseLine {
    uint32_t fire = 0;
    glm::vec3 at{0.0f};
    float seconds = 0.0f;
};

enum class UnitKind { Police, Ambulance, FireEngine };

struct ServiceUnit {
    enum class Phase {
        Dispatched,  // at the station, crew getting to the vehicle
        Driving,     // driving to the scene (or the search area)
        Staging,     // waiting back from an unsafe scene
        OnScene,     // stopped, crew out working
        Pursuit,     // chasing the suspect's car
        Transport,   // a patient aboard, driving to the hospital
        Returning,   // done: heading home (removed once out of the way)
        Blocking,    // setting up or standing at a roadblock (PursuitTactics)
    };
    uint32_t id = 0;
    UnitKind kind = UnitKind::Police;
    Phase phase = Phase::Dispatched;
    float phaseTime = 0.0f;
    uint32_t incident = 0;       // 0: the manhunt (police)
    uint32_t agent = 0;          // its vehicle (a traffic agent)
    std::vector<uint32_t> crew;  // pedestrian ids
    bool crewOut = false;
    float deadRigFor = 0.0f;     // seconds its vehicle has been dead (engine out) on the way
    float spawnIn = 0.0f;        // Dispatched: seconds until it pulls out of the station
    int station = -1;            // where it's based (index into services::stations)
    bool k9 = false;             // a dog handler's car (with the dog in the back)
    bool army = false;           // the National Guard (six stars): soldiers with rifles, a troop truck or armoured car
    bool trap = false;           // on patrol: parked by a corner with the radar on (a speed trap)
    float trapFor = 0.0f;        // seconds left sitting there
    glm::vec2 trapAt{0.0f};
    float trapYaw = 0.0f;
    bool patrol = false;         // on patrol: wandering the streets, eyes open (TrafficStops.cpp)
    glm::vec2 spawnAt{0.0f};
    glm::vec2 home{0.0f};
    std::string homeName;
    glm::vec2 scene{0.0f};       // where it's going
    glm::vec2 staging{0.0f};
    bool staged = false;
    float safeFor = 0.0f;
    uint32_t patient = 0;
    std::string hospital;
    glm::vec2 hospitalBay{0.0f};
    float eta = 0.0f;            // seconds, when dispatched
    bool siren = false;
    bool lights = false;
    // The stretcher (ambulances): where it is while carried.
    glm::vec3 stretcher{0.0f};
    float stretcherYaw = 0.0f;
    bool stretcherOut = false;
    bool loaded = false;         // the patient is in the back
    float stoppedFor = 0.0f;     // seconds the vehicle has stood still (stuck behind something?)
    float radioAt = -1e9f;       // when this unit last called something in
    float boardingSince = -1.0f; // when the crew were called back aboard (-1: not yet)
    int blockSlot = -1;          // Blocking: which place in the roadblock
    bool leavingBlock = false;   // Blocking: the block is over, crew getting back in
    // In a car chase (PursuitRoles.cpp): what this car is doing in it. Lead and
    // Follow chase the suspect's car; Intercept races (by its own route) to a
    // junction ahead of the suspect and waits in the side street; Parallel keeps
    // level one street over, ready for a turn.
    // Trail: behind them too, but hanging back 30 m or so (no conga line).
    enum class ChaseRole : uint8_t { Lead, Follow, Intercept, Parallel, Trail };
    ChaseRole chaseRole = ChaseRole::Lead;
    float roleSince = 0.0f;
    glm::vec2 roleAt{0.0f};      // Intercept: the junction
    glm::vec2 roleWait{0.0f};    // Intercept: where it waits, nose to the junction
    float roleWaitYaw = 0.0f;
    float roleEta = 0.0f;        // Intercept: its drive time there when picked (s)
    int roleSide = 0;            // Parallel: +1 the suspect's right, -1 its left
    bool roleInPlace = false;    // Intercept: waiting there
    float roleReplan = -1e9f;    // when its route was last set
    // Detectives (living city L6, investigation/): plain clothes, an unmarked car, no lights,
    // after the scene's gone quiet: they canvass whoever's about, one after another.
    bool detective = false;
    float canvassFor = 0.0f;           // seconds on scene before they're done
    std::vector<uint32_t> canvassed;   // people already asked
};

struct Incident {
    enum class Type { Crime, Accident, Medical, Fire, Hoax }; // Hoax: a fake call (nothing there)
    uint32_t id = 0;
    Type type = Type::Crime;
    glm::vec3 position{0.0f};
    std::string what;
    float time = 0.0f;
    bool closed = false;
    uint32_t patient = 0;
    uint32_t fireCar = 0;
    uint32_t structureFire = 0;  // a building fire (StructureFire::id)
    int alarm = 0;               // the alarm level it's been struck to
};

// What came out of a step, for the simulation to act on.
struct ServiceEvents {
    std::vector<glm::vec3> shots;        // officers firing (sound, panic)
    // Soldiers firing rifles: muzzle and where the round went (sound and tracers through combat/).
    struct RifleShot { glm::vec3 muzzle{0.0f}, end{0.0f}; };
    std::vector<RifleShot> rifleShots;
    float playerDamage = 0.0f;           // hit points lost this step
    // Each hit on the player: damage before Teo's toughness, and where it
    // landed (body::HitZone: 0 head, 1 torso, 2 arm, 3 leg).
    struct PlayerHit { float damage; int zone; glm::vec3 from{0.0f}; uint32_t shooter = 0; };
    std::vector<PlayerHit> playerHits;
    bool busted = false;                 // cuffed
    std::vector<std::string> messages;   // radio chatter for the screen
    std::vector<RadioLine> radio;        // what the dispatcher and units say out loud
    std::vector<glm::vec3> explosions;   // burning cars going up
    std::vector<HoseLine> hoses;         // water on burning buildings
    std::vector<Disturbance> disturbances;
    // A traffic stop ended this step: a ticket to pay (dollars; whatever the
    // wallet can't cover the game reports back with record().paid()), or the
    // bail when it ended in an arrest.
    int ticket = 0;
    int bail = 0;
    // Tyres that gave out this step after a spike strip.
    struct TyreGone { uint32_t carId; glm::vec3 position; };
    std::vector<TyreGone> tyresGone;
    // Detectives asking someone what they saw (investigation/ turns it into a statement).
    struct Interview { uint32_t person = 0; uint32_t incident = 0; };
    std::vector<Interview> interviews;
};

// A traffic stop: a patrol car lights the player up (Midnight Club style:
// pull over and take the ticket, or floor it). One at a time: it's always the player.
struct TrafficStop {
    enum class Phase {
        None,
        Lights,   // lit up: the cruiser follows, waiting for the car to pull over
        Stopped,  // pulled over: the cruiser stops behind, officers get out
        Approach, // the officer walks up to the driver's window (B-pillar)
        Window,   // licence and registration, a look inside the car
        Writing,  // back at the cruiser, writing it up
        Return,   // walking back with the ticket
        Handing,  // here's your ticket
        StepOut,  // "step out of the car": an arrest at the window
        HighRisk, // a stolen car or a warrant: guns out behind the doors, commands over the PA
        Done,     // over: the officers get back in and drive off
    };
    Phase phase = Phase::None;
    float phaseTime = 0.0f;
    float since = 0.0f;         // game time it began
    uint32_t unit = 0;          // the patrol unit
    uint32_t carId = 0;         // the player's car
    std::string plate;
    std::vector<law::Seen> seen;    // what the officer saw (and why they lit you up)
    std::vector<law::Offence> found; // what they found at the window
    bool plateBack = false;     // the plate check came back
    bool stolen = false, warrant = false, highRisk = false;
    float speedWhenLit = 0.0f;
    float stillFor = 0.0f;
    float cuffing = 0.0f;       // seconds the officer has been cuffing
    glm::vec3 carAt{0.0f};      // where the player's car is (kept when he gets out)
    glm::quat carRot{1.0f, 0.0f, 0.0f, 0.0f};
    int carModel = 0;
    glm::vec3 window{0.0f};     // where the officer stands to talk (behind the driver's door)
    int commands = 0;           // PA commands given so far (high-risk stop)
    float sirenOn = -1.0f;      // game time the full siren went on (-1: just lights)
    law::Verdict verdict;
    bool decided = false;
    std::string prompt;         // the HUD line ("PULL OVER", "Officer at your window")
    std::string command;        // what the officer just said or shouted (PA, at the window)
    float commandAt = -100.0f;
    bool active() const { return phase != Phase::None && phase != Phase::Done; }
    // Pulled over and the officers are out (the dash cam's moment).
    bool pulledOver() const { return active() && phase != Phase::Lights; }
};

// The city's 911 room (in the 1st District station, places/): who's at the
// radio consoles and whether the radio still works.
struct DispatchDesk {
    bool known = false;   // false: no such room in this world (dispatch always works)
    int dispatchers = 2;  // at their consoles and able to work
    bool radio = true;    // the radio equipment is in one piece
    bool ok() const { return !known || (dispatchers > 0 && radio); }
};

// How calls are getting through.
enum class DispatchMode {
    Normal, // Shy Town dispatch on the air
    Down,   // nobody on the radio: 911 calls ring out, nobody new is sent
    Backup, // the county's dispatchers have the city's traffic: slower, fewer details
};

class EmergencyServices {
public:
    EmergencyServices(const std::vector<CarModelData>& models, int policeModel, int ambulanceModel, int engineModel);

    // Drops every unit, fire and incident (and their people and vehicles).
    void clear(TrafficSystem& traffic, PedestrianSystem& people);
    // Somebody called 911. `described`: what the suspect looked like then.
    void call(const World& world, const PoliceCall& call, const SuspectDescription& described, float time);
    // Detectives to a crime scene after it's quiet (investigation/): an unmarked car from the
    // nearest station, two in plain clothes who walk the scene and canvass for `canvass` seconds.
    // Returns the unit (null: nobody free); its incident() is a new report at `scene`.
    ServiceUnit* sendDetectives(const World& world, const glm::vec3& scene, const std::string& what, float time, float canvass = 240.0f);
    void step(const World& world, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars,
              const redline::physics::PhysicsWorld& physics, const PlayerStatus& player,
              const std::vector<Disturbance>& disturbances, float time, float dt, ServiceEvents& out);

    // The buildings on fire now (call every step before step(); the game
    // gets them from the destruction system).
    void setStructureFires(std::vector<StructureFire> fires) { m_structureFires = std::move(fires); }
    const std::vector<StructureFire>& structureFires() const { return m_structureFires; }
    // Most engines sent to one building (a 3-11 in Chicago is far more; the
    // streets and the frame rate can't take that many).
    int maxStructureEngines = 4;
    // A car catches fire (after `smoulder` seconds of smoke).
    void igniteCar(Car& car, float smoulder = 0.0f);
    // Fuel pouring out under a burning car: it goes up within `seconds`, not the usual minute or so.
    void hurryExplosion(uint32_t carId, float seconds);
    // A blast tore the fuel tank open beside a flame: the fuel goes up in a
    // fireball in `seconds` (the car catches now if it wasn't burning).
    void cookOff(Car& car, float seconds);
    bool burning(uint32_t carId) const;
    // The player was arrested or died: the manhunt is over, everyone goes back to work.
    void standDown();

    // How sure this officer is that they've spotted the suspect (0..1; stealth/ shows it as their meter).
    float spotted(uint32_t personId) const
    {
        auto it = m_crew.find(personId);
        return it == m_crew.end() ? 0.0f : it->second.spotted;
    }
    WantedLevel& wanted() { return m_wanted; }
    const WantedLevel& wanted() const { return m_wanted; }
    const std::vector<std::unique_ptr<ServiceUnit>>& units() const { return m_units; }
    const std::vector<CarFire>& fires() const { return m_fires; }
    const std::vector<Incident>& incidents() const { return m_incidents; }
    ServiceUnit* unitForAgent(uint32_t agentId);
    const ServiceUnit* unitForAgent(uint32_t agentId) const;
    // Is it safe for paramedics and firefighters to go in here?
    bool sceneSafe(glm::vec2 where, float time) const;
    // A line for the title bar: wanted stars, what the police know, who's coming.
    std::string status(float time) const;
    // Something said over the police radio next step (from outside, e.g. "officer down").
    void radioLine(const RadioLine& line, float delay = 0.0f)
    {
        m_lastRadioAt = std::max(m_lastRadioAt, m_time + delay);
        m_pendingRadio.push_back({m_time + delay, line});
    }
    // A crime the police now know about: the wanted level's heat (WantedLevel::crime),
    // scaled up by the record (repeat offenders ramp faster), and noted on the record.
    void crime(int stars, const glm::vec3& where, float time, const SuspectDescription& description, bool seenByOfficer);
    // Teo's record: tickets, warrants, stolen and wanted cars (TrafficLaw.h).
    law::Record& record() { return m_record; }
    const law::Record& record() const { return m_record; }
    // The traffic stop under way (or the last one, phase Done).
    const TrafficStop& trafficStop() const { return m_stop; }
    // The last stop's outcome, for the HUD's citation card (game time it was handed over).
    const law::Verdict& lastVerdict() const { return m_lastVerdict; }
    float lastVerdictAt() const { return m_lastVerdictAt; }
    // Patrol cars driving around near the player when nobody's wanted (0: none, as in
    // the checks that need quiet streets; the game sets 3).
    int patrolCars = 0;
    // Dev menu, flags and checks: a patrol car pulls in behind the player's car and lights it
    // up next step (for speeding; `felony`: the car comes back stolen).
    void requestTrafficStop(bool felony) { m_stopRequest = felony ? 2 : 1; }
    // An officer on the radio from wherever the nearest police unit is (for "officer down").
    void officerRadio(const std::string& text, bool urgent);
    // A unit's radio name: "Squad 14", "Medic 3", "Engine 5".
    static std::string callsign(const ServiceUnit& u);
    int policeModel() const { return m_policeModel; }
    int ambulanceModel() const { return m_ambulanceModel; }
    int engineModel() const { return m_engineModel; }

    int maxPolice = 7, maxAmbulances = 3, maxEngines = 2;
    // Six stars: National Guard trucks and armoured cars hunting at once (on top of maxPolice).
    static constexpr int kArmyUnits = 4;
    bool k9Enabled = true;
    // A fake 911 call from a payphone: shots fired right there. Ties up police
    // cars for a few minutes (fewer for the same phone again). Returns what happened, for the screen.
    std::string hoaxCall(const World& world, const glm::vec3& phone, float time);
    // A 911 call from Teo's own phone (phone/Phone.h): kind 1 police, 2 ambulance,
    // 3 fire. Real units come. Unlike a payphone the number is traced: a third
    // call about nothing within a quarter hour is a star (`description`: Teo as he
    // looks now). `someoneDown`: a person lying hurt within 150 m of the caller.
    struct PhoneCallAnswer {
        std::string operatorLine; // what the 911 operator says next
        std::string banner;       // for the screen
        bool traced = false;      // false report: the police want a word
    };
    PhoneCallAnswer phoneCall(const World& world, const glm::vec3& caller, int kind, bool someoneDown,
                              const SuspectDescription& description, float time);
    // The 911 room, as the places see it (call every step).
    void setDispatchDesk(const DispatchDesk& desk) { m_desk = desk; }
    DispatchMode dispatchMode() const { return m_mode; }
    // How long dispatch is dark before the county takes over (seconds).
    float backupAfter = 150.0f;
    bool arrests = true;               // false: officers never cuff the player (checks that need the scene to play out)
    int heldCalls() const { return int(m_held.size()); }

    // Ending a chase (PursuitTactics.h): the PIT from 2 stars, spikes from 3,
    // a full roadblock from 4. Off: they only follow.
    bool tactics = true;
    struct PitState {
        enum class Stage { None, Approach, Strike };
        Stage stage = Stage::None;
        uint32_t unit = 0;
        float side = -1.0f;
        float since = 0.0f, ready = 0.0f;
        float nextAt = 0.0f, judgeAt = -1.0f, lastOnAir = -1e9f;
        glm::vec2 headingBefore{0.0f, 1.0f};
        uint32_t carId = 0, lastUnit = 0;
        bool lastSpun = false;
        int strikes = 0, spun = 0; // so far
    };
    const PitState& pit() const { return m_pit; }
    struct Roadblock {
        bool active = false;
        bool staged = false;  // laid out by a check or the dev menu
        bool set = false;     // every car sent is across the road
        int lookAt = 0;       // planning: how many junctions ahead to try next (0: not looking)
        bool lone = false;    // ... and settling for one car, since no two can make it
        bool spikes = false;
        bool army = false;    // six stars: National Guard trucks, soldiers firing from behind them (no spikes)
        pursuit::BlockPoint at;
        std::vector<uint32_t> units;
        float orderedAt = 0.0f, awaySince = -1.0f, nextAt = 0.0f, thrownAt = 0.0f;
        float recheckAt = 0.0f; // next look at whether its cars can still make it first
        int calledOff = 0;      // blocks called off because the suspect would beat their cars there
        uint32_t strip = 0;   // the strip thrown from it (0: not yet)
        int setUp = 0;        // how many so far
        int armySetUp = 0;    // ... of them the Guard's
        int roundsFired = 0;  // soldiers firing from behind the trucks
    };
    const Roadblock& roadblock() const { return m_block; }
    const std::vector<pursuit::SpikeStrip>& spikeStrips() const { return m_strips; }
    const std::vector<pursuit::TyreLeak>& tyreLeaks() const { return m_leaks; }
    int timesSpiked() const { return m_spiked; }
    uint32_t throwSpikes(const World& world, glm::vec2 from, glm::vec2 to, float time, uint32_t unit = 0);
    void pullSpikes(uint32_t id, float time);
    // Dev menu, flags and checks: a roadblock already standing `blocks` junctions
    // ahead of the way the player faces (its cars are put there, not driven in).
    // army: the National Guard's (its trucks, its soldiers, rifles instead of spikes).
    void requestRoadblock(int blocks, int cars, bool army = false)
    {
        m_blockRequest = blocks;
        m_blockRequestCars = cars;
        m_blockRequestArmy = army;
    }
    // Car chases with roles (PursuitRoles.cpp, AI5): a lead and a follow car behind
    // the suspect, cars racing ahead by their own routes to cut them off at a
    // junction, cars keeping level a street over. Off: everyone just follows.
    bool chaseRoles = true;
    struct ChaseStats {
        int intercepts = 0;   // cars sent to cut the suspect off
        int inPlace = 0;      // ... that got there and waited
        int joined = 0;       // ... and pulled out after the suspect as they came through
        int called = 0;       // ... called off (the suspect turned away, or it took too long)
        int late = 0;         // ... still on the way when the suspect came through
        int parallels = 0;    // cars sent to keep level a street over
        int plans = 0;
        float worstPlanMs = 0.0f; // the slowest plan (route fields included)
    };
    const ChaseStats& chaseStats() const { return m_chaseStats; }
    // The police helicopter (AirSupport.h), from 3 stars.
    bool airSupport = true;
    // Officers and soldiers in a gunfight on foot fight from cover (ai/CombatBrain.h);
    // off: the old way, walking up to range and standing to shoot (--no-cover-ai).
    bool coverAi = true;
    const AirUnit& air() const { return m_air; }
    // The police gunfight brain (cover, peeks): null until the first gunfight.
    // The search for a lost suspect (ai/SearchMap.h): where they could be, and
    // what each searching officer is looking at (the minimap's vision cones,
    // the flashlight beams at night).
    struct SearchEye {
        uint32_t id = 0;
        glm::vec3 eye{0.0f};
        ai::VisionFan fan;
        bool torch = false;     // flashlight on (dark out)
        bool sweeping = false;  // stopped, looking round
    };
    const ai::SearchMap& searchMap() const { return m_search; }
    const std::vector<SearchEye>& searchEyes() const { return m_searchEyes; }
    const SearchEye* searchEyeOf(uint32_t id) const; // null: not out searching
    bool searchAi = true;       // false: the old way (random points round the last sighting)
    int suppressingShots() const { return m_suppressingShots; } // blind rounds fired at where the suspect went to ground
    const ai::CombatBrain* combatBrain() const { return m_brain.get(); }
    void requestAir() { m_airRequest = true; } // dev menu, flags and checks: overhead right now
    // The National Guard's gunship (AirSupport.h), at six stars.
    const AirUnit& armyAir() const { return m_armyAir; }
    void requestArmyAir() { m_armyAirRequest = true; } // dev menu, flags and checks: overhead right now
    // ... and a patrol car parked with its radar on, `blocks` junctions ahead.
    void requestSpeedTrap(int blocks) { m_trapRequest = blocks; }
    // Police dogs and the scent they follow.
    const std::vector<K9Dog>& dogs() const { return m_dogs; }
    const ScentTrail& scent() const { return m_scent; }
    ScentTrail& scent() { return m_scent; }
    // How many vehicles each station has (a finite pool: units tied up at one
    // call can't answer the next, so help comes from further away).
    static int roster(const Station& s, UnitKind kind, bool k9 = false, bool army = false);
    // The vehicle a unit drives (police car, ambulance, engine, troop truck, armoured car).
    int modelOf(const ServiceUnit& u) const;
    // Vehicles of a kind not out on a call, island-wide and at one station.
    int freeUnits(const World& world, UnitKind kind) const;

    // What each crew member is doing (by person id).
    struct CrewState {
        enum class Task {
            Idle, ToScene, Investigate, Interview, Search, Chase, Arrest, Shoot, Comply, ToVehicle, Aboard,
            ToPatient, Treat, Carry, Hose, Standby,
            Rescue, Drag, FirstAid, // an officer pulling a wounded partner to cover and working on them
        };
        Task task = Task::Idle;
        float timer = 0.0f;
        int burst = 0;  // soldiers: rounds into the current three-round burst
        glm::vec2 point{0.0f};
        uint32_t other = 0;       // a witness, a patient
        float shootIn = 1.0f;
        float spotted = 0.0f;     // building up to recognising the suspect
        float lastSaw = -100.0f;  // game time this officer last saw the suspect
        int slot = 0;             // which side of the patient / which door
        bool inCover = false;     // (a wounded officer) already pulled behind the car
        float doorFor = 0.0f;     // (boxed in) seconds spent getting to this door without reaching it
        // Getting somewhere and not getting closer (an open car door, a body, a bin):
        // side-step out of it for a moment, alternating sides.
        float bestGap = 1e9f, stuckFor = 0.0f, sidestepUntil = 0.0f;
        glm::vec2 sidestepTo{0.0f};
        int sidestepSide = 1;
        int sidesteps = 0;        // in a row: each goes further (out past the end of a row of cars)
    };

private:
    // Ending a chase (PursuitTactics.cpp).
    void stepPit(const World& w, TrafficSystem& traffic, const PedestrianSystem& people, const PlayerStatus& player, float time, float dt,
                 ServiceEvents& out);
    void stepSpikes(CarSystem& cars, const PlayerStatus& player, float time, ServiceEvents& out);
    // Car chase roles (PursuitRoles.cpp): who leads, who cuts off, who runs parallel.
    void stepChaseRoles(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time);
    // A unit with an Intercept or Parallel role drives it (false: it has none, or just gave it up).
    bool chaseRoleDrives(const World& w, TrafficSystem& traffic, const PlayerStatus& player, ServiceUnit& u, TrafficAgent& a, float time);
    void dropChaseRole(ServiceUnit& u, TrafficAgent* a, float time);
    float m_chaseRolesAt = 0.0f;
    ChaseStats m_chaseStats;
    void stepRoadblock(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time, ServiceEvents& out);
    void assignToBlock(const World& w, TrafficSystem& traffic, ServiceUnit& u);
    void endRoadblock(float time);
    void blockingUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const redline::physics::PhysicsWorld& physics,
                      const PlayerStatus& player, ServiceUnit& u, TrafficAgent& a, float time, float dt, ServiceEvents& out);
    void blockFire(const redline::physics::PhysicsWorld& physics, const PlayerStatus& player, ServiceUnit& u, Pedestrian& p, float time, float dt,
                   ServiceEvents& out);
    bool stageRoadblock(const World& w, TrafficSystem& traffic, const PlayerStatus& player, int blocks, int cars, float time, bool army = false);
    bool boxedIn(PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u, size_t member, float time, float dt, ServiceEvents& out);
    PitState m_pit;
    Roadblock m_block;
    std::vector<pursuit::SpikeStrip> m_strips;
    std::vector<pursuit::TyreLeak> m_leaks;
    uint32_t m_nextStrip = 1;
    int m_spiked = 0, m_blockRequest = 0, m_blockRequestCars = 0;
    bool m_blockRequestArmy = false;
    float m_lastSpiked = -1e9f, m_boxedOnAir = -1e9f;
    float m_carStillFor = 0.0f; // seconds the suspect's car has been stopped
    float m_doorTimer = 0.0f, m_doorStep = -1.0f;

    void stepAir(AirUnit& a, bool& request, const World& w, const redline::physics::PhysicsWorld& physics, const PlayerStatus& player,
                 float time, float dt, ServiceEvents& out);
    void callAir(AirUnit& a, const World& w, const PlayerStatus& player);
    void airGunner(AirUnit& a, const redline::physics::PhysicsWorld& physics, const PlayerStatus& player, float time, float dt, ServiceEvents& out);
    void stageSpeedTrap(const World& w, TrafficSystem& traffic, const PlayerStatus& player, int blocks);
    AirUnit m_air, m_armyAir;
    bool m_airRequest = false, m_armyAirRequest = false;
    int m_trapRequest = 0;

    // Traffic enforcement (TrafficStops.cpp): patrols, offences seen, the stop itself.
    void enforceTraffic(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const redline::physics::PhysicsWorld& physics,
                        const PlayerStatus& player, float time, float dt, ServiceEvents& out);
    void patrolUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u,
                    float time, float dt, ServiceEvents& out);
    void stopUnit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u,
                  float time, float dt, ServiceEvents& out);
    ServiceUnit* spawnPatrol(const World& w, TrafficSystem& traffic, const PlayerStatus& player, float time);
    void startStop(const World& w, ServiceUnit& u, const PlayerStatus& player, const law::Seen* why, bool plateHit, float time);
    void fleeStop(const World& w, ServiceUnit& u, const PlayerStatus& player, float time, ServiceEvents& out, const char* how);
    void endStop(ServiceUnit* u, float time);
    void joinManhunt(const World& w, TrafficSystem& traffic, ServiceUnit& u, float time);
    std::string stopCarText(const PlayerStatus& player, float time) const;
    TrafficStop m_stop;
    law::Record m_record;
    law::Verdict m_lastVerdict;
    float m_lastVerdictAt = -1e9f;
    float m_nextPatrolAt = 0.0f;
    std::unordered_map<uint32_t, float> m_plateChecked; // car id -> when a patrol last ran its plate
    bool m_fledActive = false;   // the manhunt under way began with a fled stop (a warrant if he gets away)
    uint32_t m_seenSeed = 1;
    int m_stopRequest = 0; // requestTrafficStop: 1 a stop, 2 a felony stop

    ServiceUnit* dispatch(const World& world, UnitKind kind, glm::vec2 scene, uint32_t incident, bool siren, float time, bool k9 = false,
                          bool army = false);
    void k9Unit(const World& world, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u,
                float time, float dt, ServiceEvents& out);
    void stepDog(const World& world, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u, K9Dog& dog, float time,
                 float dt, ServiceEvents& out);
    K9Dog* dogFor(uint32_t unit);
    void spawnVehicle(const World& world, TrafficSystem& traffic, ServiceUnit& u);
    void crewOut(const World& world, TrafficSystem& traffic, PedestrianSystem& people, ServiceUnit& u);
    bool crewAboard(TrafficSystem& traffic, PedestrianSystem& people, ServiceUnit& u, bool run);
    void police(const World& world, TrafficSystem& traffic, PedestrianSystem& people, const redline::physics::PhysicsWorld& physics,
                const PlayerStatus& player, ServiceUnit& u, float time, float dt, ServiceEvents& out);
    void ambulance(const World& world, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player,
                   ServiceUnit& u, float time, float dt, ServiceEvents& out);
    // Officer down: their partner runs over, drags them behind the patrol
    // car (away from the shooter) and keeps pressure on the wound until the
    // ambulance comes. Returns the officer who's busy with it (0: none).
    uint32_t rescueOfficers(const World& world, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u,
                            const glm::vec3& carPos, glm::vec2 carForward, float time, float dt);
    void fireEngine(const World& world, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars, ServiceUnit& u,
                    float time, float dt, ServiceEvents& out);
    void updateFires(const World& world, CarSystem& cars, PedestrianSystem& people, const PlayerStatus& player, float time,
                     float dt, ServiceEvents& out);
    void updateStructureFires(const World& world, PedestrianSystem& people, const PlayerStatus& player, float time,
                              ServiceEvents& out);
    void findCasualties(const World& world, PedestrianSystem& people, const PlayerStatus& player, float time);
    void watch(const redline::physics::PhysicsWorld& physics, TrafficSystem& traffic, PedestrianSystem& people,
               const PlayerStatus& player, const std::vector<Disturbance>& disturbances, float time, float dt);
    bool vehiclePose(TrafficSystem& traffic, const ServiceUnit& u, glm::vec3& pos, glm::quat& rot) const;
    glm::vec2 stagingPoint(const World& world, glm::vec2 scene, glm::vec2 from) const;
    // Where a unit draws up for `scene`: an engine at a fire set well back from the road, in the street out front.
    glm::vec2 drawUpAt(const World& world, UnitKind kind, glm::vec2 scene) const;
    Incident* incident(uint32_t id);
    void say(ServiceEvents& out, const std::string& text);
    // The dispatcher, and a unit, on the radio (`when`: game time it's said).
    void dispatchSays(float when, const std::string& text, bool urgent = false, bool overlap = false);
    void unitSays(float when, const ServiceUnit& u, const std::string& text, bool urgent = false, bool overlap = false);
    void crewDispatch(float when, const ServiceUnit& u, const std::string& text, bool urgent = false, bool overlap = false);
    // Background traffic from other units now and then, so the radio's never dead air.
    void chatter(const World& world, const PlayerStatus& player, float time);
    // A unit arriving tells dispatch what it's looking at (who's down, how bad, what it needs).
    void sceneReport(const World& world, const PedestrianSystem& people, const ServiceUnit& u, const Incident* inc,
                     const PlayerStatus& player, bool manhunt, float time);

    const std::vector<CarModelData>& m_models;
    int m_policeModel, m_ambulanceModel, m_engineModel;
    int m_armyTruckModel = -1, m_armyApcModel = -1; // the National Guard's (six stars)
    int m_detectiveModel = -1; // the patrol car's civilian twin (an unmarked car)
    float m_armyOnAirAt = -1e9f;
    WantedLevel m_wanted;
    std::vector<std::unique_ptr<ServiceUnit>> m_units;
    std::vector<CarFire> m_fires;
    std::vector<StructureFire> m_structureFires;
    std::vector<Incident> m_incidents;
    std::unordered_map<uint32_t, CrewState> m_crew;

    // Gunfights on foot (ai/CombatBrain.h): cover, peeking, moving up, falling back.
    // `m_sideKnows` = what the police side knows of the suspect (the radio).
    void stepFighters(const World& w, CarSystem& cars, const PlayerStatus& player, float time);
    void squadChatter(ServiceEvents& out, float time);
    // The search (PoliceSearch.cpp): run the probability map, look, and pick where to go next.
    void stepSearch(const World& w, const PedestrianSystem& people, const redline::physics::PhysicsWorld& physics, const PlayerStatus& player,
                    float time, ServiceEvents& out);
    // An officer in a manhunt with nobody in sight: where to go and look (false: no search map running).
    bool searchOrders(const Pedestrian& p, CrewState& cs, const PlayerStatus& player, float time, Pedestrian::Orders& o);
    ai::FightOrders fightFromCover(const World& w, const redline::physics::PhysicsWorld& physics, const PlayerStatus& player,
                                   const ServiceUnit& u, const Pedestrian& p, bool seesSuspect, float time, float dt);
    std::unique_ptr<ai::CombatBrain> m_brain;
    const World* m_brainWorld = nullptr;
    const PedestrianSystem* m_brainPeople = nullptr;
    ai::Belief m_sideKnows;
    float m_lastSquadShout = -1e9f;
    int m_suppressingShots = 0;
    ai::SearchMap m_search;
    std::vector<SearchEye> m_searchEyes;
    struct Searcher {
        glm::vec2 target{0.0f};
        bool hasTarget = false;
        float arrivedAt = -1.0f;  // started looking round (game time; -1 on the way)
        glm::vec2 lookDir{0.0f, 1.0f};
        float lastLook = -1e9f;   // last vision fan cast
        float pickedAt = 0.0f;
    };
    std::unordered_map<uint32_t, Searcher> m_searchers;
    float m_lastClear = -1e9f;
    const PedestrianSystem* m_searchPeople = nullptr; // set each step by stepSearch
    std::string m_pendingShout; // a searcher's call ("Clear!"), shown with the squad's shouts
    uint64_t m_brainStep = 0;
    std::unordered_map<uint32_t, float> m_downSince; // casualties: when they went down
    std::vector<uint32_t> m_patients;                // already someone's patient
    uint32_t m_nextUnit = 1, m_nextIncident = 1;
    float m_nextPoliceAt = 0.0f;
    float m_lastGunfire = -1e9f;
    glm::vec3 m_gunfireAt{0.0f};
    float m_complyTimer = 0.0f;
    float m_arrestTimer = 0.0f;
    std::vector<std::pair<float, std::string>> m_pendingMessages;
    std::vector<std::pair<float, RadioLine>> m_pendingRadio;
    radio::RadioEditor m_radioEditor; // keeps the scanner to meaningful lines (RadioEditor.h)
    float m_lastRadioAt = -100.0f; // when the latest dispatch or unit line was (or is due) on the air
    std::string m_vehicleOnAir;   // the suspect vehicle the radio last gave out
    int m_starsOnAir = 0;
    int m_detailsOnAir = 0;       // how many details of the description dispatch has read out
    float m_lastDescriptionOnAir = -1e9f;
    float m_lastEyesOn = -1e9f;
    float m_lastShotsOnAir = -1e9f;
    float m_lastFootPursuit = -1e9f;
    bool m_complyOnAir = false;
    float m_nextChatter = 25.0f;
    uint32_t m_radioSeed = 1;
    const World* m_world = nullptr;
    TrafficSystem* m_traffic = nullptr;
    ScentTrail m_scent;
    std::vector<K9Dog> m_dogs;
    float m_nextK9At = 0.0f;
    bool m_playerWasInCar = false;
    float m_lastNoUnitsOnAir = -1e9f;
    // Dispatch off the air.
    struct HeldCall {
        PoliceCall call;
        SuspectDescription described;
    };
    void stepDispatchDesk(const World& w, float time);
    DispatchDesk m_desk;
    DispatchMode m_mode = DispatchMode::Normal;
    float m_deskDownAt = -1.0f;
    int m_radioCheck = 0;
    std::vector<HeldCall> m_held;
    struct PhoneCall {
        glm::vec2 at;
        float time;
    };
    std::vector<PhoneCall> m_phoneCalls;
    std::vector<float> m_falseReports;      // Teo's own phone: calls about nothing (game time)
    glm::vec2 m_callAmbulanceAt{0.0f}, m_callFireAt{0.0f};
    float m_callAmbulanceTime = -1e9f, m_callFireTime = -1e9f;
    float m_nextHeldAt = 0.0f;
    float m_time = 0.0f;
};

} // namespace sandbox
