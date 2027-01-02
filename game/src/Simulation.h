#pragma once
// The game's simulation: physics, the player and the props, stepped at a
// fixed 60 times a second. It never touches the renderer, so the same code
// can later run on an online server (with no window at all) and on every
// player's machine.

#include "PeriodTraffic.h"
#include "Cars.h"
#include "CharacterMeshes.h"
#include "Pedestrians.h"
#include "Player.h"
#include "Props.h"
#include "Traffic.h"
#include "vehicles/Occupants.h"
#include "body/Body.h"
#include "city/CityServices.h"
#include "dice/DiceSystem.h"
#include "encounters/Encounters.h"
#include "World.h"
#include "combat/Combat.h"
#include "destruction/DestructionSystem.h"
#include "fuel/FuelSystem.h"
#include "fire/FireHeat.h"
#include "nuclear/Reactor.h"
#include "construction/Construction.h"
#include "destruction/HeroSystem.h"
#include "destruction/Spans.h"
#include "destruction/Skyscrapers.h"
#include "destruction/PropKnocks.h"
#include "damage/Scene.h"
#include "fight/FightSystem.h"
#include "hunting/Hunting.h"
#include "hud/HudLogic.h"
#include "power/PowerGrid.h"
#include "stealth/Stealth.h"
#include "services/Services.h"
#include "wildlife/Wildlife.h"
#include "city/OpenHydrants.h"
#include "weather/BodyCold.h"
#include "weather/LakeIce.h"
#include "weather/SnowTracks.h"
#include "weather/CloudSky.h"
#include "weather/WeatherSystem.h"
#include "weather/StormDamage.h"
#include "weather/Hail.h"
#include "weather/Floods.h"
#include "vehicles/Amphibian.h"
#include "water/BoatSeasons.h"
#include "water/Boats.h"
#include "bikes/Bikes.h"
#include "aircraft/Aircraft.h"
#include "water/WaterSystem.h"
#include <redline/physics/CollisionStreamer.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <functional>
#include <memory>
#include <iosfwd>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "life/Changes.h"
#include <utility>
#include <optional>
#include <vector>

namespace sandbox {
class CarFences;
class WalkIn;

namespace memory {
class MemoryStore;
class Reputation;
class RevengeDirector;
class Memorials;
struct Memorial;
class FeudBook;
}
namespace investigation {
class Cases;
struct CrimeScene;
}
namespace life {
class LifeSystem;
}

struct SimInput : PlayerInput {
    bool dropProp = false; // drop something in front of the player
    bool greet = false;      // on foot: say hello to the person in front (H)
    bool antagonize = false; // on foot: needle them instead (Shift+H)
    bool blast = false;    // a shock wave a few metres ahead (for testing ragdolls)
    bool enterExit = false; // get into the nearest car, or out of this one
    redline::physics::DriverInput drive; // pedals and steering, while in a car
    float boatDive = 0.0f;               // a submarine's dive control (+1 down .. -1 up)
    std::array<float, 6> levers{};       // a working machine's levers (-1..1: lift, swing, reach, tilt, swing2, reach2), Car::levers
    combat::CombatInput combat;          // weapons: aim, fire, reload, switch
    hunting::HuntingInput hunting;       // skin, trade, hunter's eye
    power::PowerInput power;             // E at a substation: cut the padlock, trip the breakers
    bool payphone = false;               // E at a payphone: call in a fake shots-fired
    fight::FightInput fight;             // hand to hand: strike, kick, guard, slip, style (grab comes from enterExit)
    bool enterHeld = false;              // the enter / grab key (F) is held down
    bool wakeUp = false;                 // wasted: done watching, wake up at the hospital
    bool reactorValve = false;           // E at Unit 0's annex door: open the emergency cooling valve
    bool cityAct = false;                // E at the impound gate: pay and get your car back
    bool cityBrowse = false;             // N at a street vendor's cart: the next thing on the menu
    int cash = 0;                        // the wallet (places/ keeps it): what the impound can take
    bool diceAct = false;                // E at a dice game: get in, do what's picked; hand it over to a robber
    // The vehicle's switches (vehicle menu, direct keys: vehicles/VehicleControls.h), worked this frame.
    std::vector<vehicles::Command> vehicleCommands;
    bool leaveRunning = false;   // a second press of exit just after getting out: the last car's engine stays on
    bool duck = false;           // held: duck behind the wheel
    bool carBoost = false;       // testing (dev menu "Boost for cars"): a shove forward on the player's car this step
    bool flashHighBeams = false; // held: flash the high beams
    bool encounterAct = false;           // E at a street event (encounters/): pick up the bag, give it back, help...
    bool encounterHeld = false;          // ... E held down: the darker option (keep it, rob them)
    float bikeLean = 0.0f;               // on a bike: the rider's weight, -1 back (wheelie) .. +1 forward over the bars
    bool bikeBell = false;               // on a bike: ring the bell (H); on a motorbike, the horn
    bool bikeGearUp = false, bikeGearDown = false; // on a motorbike: C / Z change gear yourself (it shifts itself too)
    bool bikeSiren = false;              // on a police bike: G turns the lights and siren on or off
    city::ExcavatorControls excavator;   // at an excavator's levers (ExcavatorRide.cpp)
    aircraft::FlightInput flight;        // in an aircraft's captain's seat: the controls (AircraftSim.cpp)
    bool askPilot = false;               // Y in an aircraft: the crew's pilot flies (a tour), or takes the controls back
};

// Climbing into an excavator's cab, working it, climbing out (ExcavatorRide.cpp).
struct ExcavatorRide {
    enum class Phase : uint8_t { None, ClimbIn, Seated, ClimbOut };
    uint32_t id = 0;               // the machine (CityServices::excavator)
    Phase phase = Phase::None;
    float t = 0.0f;                // seconds into this phase
    glm::vec3 startPelvis{0.0f};   // where he was standing (in the house's frame) when he started climbing in
    float startYaw = 0.0f;         // which way he faced (house frame)
    static constexpr float kClimbIn = 2.0f, kClimbOut = 0.8f;
};

// Getting into a car and out of it, as people do it (CarBoarding.cpp): to the driver's door and
// open it, duck in and sit, pull it shut; and out the same way back. The car is his from the first
// moment (the police, the radio, the camera), but it doesn't drive until he is in the seat.
struct CarBoarding {
    enum class Phase : uint8_t { None, Walk, In, Out, Stop }; // Walk: on foot, to the door (the car isn't his yet); Stop: braking to get out
    Phase phase = Phase::None;
    uint32_t carId = 0;
    int door = 0;                 // softbody PartKind order: 0 front left (+x), 1 front right
    float t = 0.0f;               // seconds into it
    glm::vec3 startPelvis{0.0f};  // car frame
    float startYaw = 0.0f;        // car frame (0 = facing the way the car points)
    float standY = 0.0f;          // car frame: the ground where he stands at the door
    float approach = 0.4f;        // seconds to the door from where he was (a step, or a few)
    bool across = false;          // in by the passenger's door: a slide over to the wheel at the end
    float length() const { return phase == Phase::In ? kIn + (approach - 0.4f) + (across ? 0.45f : 0.0f) : kOut; }
    static constexpr float kIn = 2.0f, kOut = 1.7f;
};

// Something to draw that moved this step: where it was and where it is now.
struct Moving {
    redline::physics::BoneTransform previous, current;
    redline::physics::BoneTransform at(float t) const;
};

class Simulation {
public:
    static constexpr float kStep = 1.0f / 60.0f;

    // Tests set this before making a Simulation: the world's collision is built
    // in step with the game (not on background threads as it's ready), so every
    // run plays out exactly the same.
    static inline bool deterministic = false;
    explicit Simulation(std::shared_ptr<const World> world);
    ~Simulation();

    // Runs as many fixed steps as `frameSeconds` covers (at most 5).
    void update(const SimInput& input, float frameSeconds);
    // Wall-clock milliseconds the steps of one update may take before the rest
    // are dropped (the game slows down a little instead of the frame rate falling
    // into a spiral: slow steps -> long frames -> more steps per frame -> ...).
    // 0 = no limit. The 12-20 playtest sat at 8 FPS for minutes because of that spiral.
    float stepBudgetMs = 25.0f;
    // Steps dropped to keep within the budget, since the start (live stats, logs).
    uint64_t stepsDropped() const { return m_stepsDropped; }
    // How long the last step took (ms, wall clock).
    float lastStepMs() const { return m_lastStepMs; }
    // How far between the last two steps the frame is (0..1), for smooth drawing.
    float blend() const { return m_accumulator / kStep; }

    // A new world (e.g. a new seed): everything is dropped and the player
    // starts again at the world's spawn.
    void setWorld(std::shared_ptr<const World> world);
    // waitForGround = false: no collision wait (a teleport that keeps the game held until warmCollision() says yes).
    void spawnPlayer(const glm::vec3& feet, float yaw, bool waitForGround = true);
    // Asks for solid ground within `radius` of `pos` without waiting; true once it's all there.
    bool warmCollision(const glm::vec3& pos, float radius) { return m_collision->warm(pos, radius); }
    // Puts the player on the ground under (x, z), loading collision first (out in the lake: on the
    // nearest dry land). `castFrom`: look for the floor below this height (indoors: under the roof).
    void dropPlayerAt(float x, float z, float yaw, float castFrom = 1500.0f);
    // In the lake at (x, z), swimming (if there's water there; else on the ground).
    void putPlayerInWater(float x, float z, float yaw);
    void spawnProp(PropKind kind, const glm::vec3& position, float yaw, const glm::vec3& velocity = glm::vec3(0.0f));
    void spawnPlayground(); // a few props next to the player
    // Dev menu "Stop and reset stress test": clears what stress tests (and
    // fights) leave behind: props, every car (wrecks and fires with them),
    // people, animals, police/EMS/fire units and the wanted level, fights,
    // stealth alarms; the power grid comes back on and the player stands up
    // healthy where they are (out of any car). Traffic, crowds and parked
    // cars fill back in on their own.
    void resetAfterStressTest();
    // A shock wave: knocks people, props and cars away from `centre` (the B key; the dev menu's explosion tests).
    // highExplosive: a real detonation (grenades, charges, rockets). Otherwise
    // a fuel or gas explosion: a deflagration, as hard up close, but the
    // pressure falls off much sooner (far fewer windows broken down the street).
    void blastAt(const glm::vec3& centre, float radius, float strength, bool highExplosive = false);

    // A payphone in reach: its prompt ("E: call 911..."), or empty.
    const std::string& payphonePrompt() const { return m_payphonePrompt; }
    Player& player() { return *m_player; }
    const Player& player() const { return *m_player; }
    const std::array<Moving, redline::physics::BoneCount>& playerBones() const { return m_playerBones; }

    struct Prop {
        PropKind kind;
        JPH::BodyID body;
        Moving motion;
    };
    const std::vector<Prop>& props() const { return m_props; }
    // The road and line crews' cones near the player are loose physics cones (a car or a blast sends them
    // flying, bullets knock them): where cone `i` of crew `crew` stands now, its foot (false: not a body, drawn
    // on its spot).
    bool crewConePose(uint32_t crew, int i, float blend, glm::vec3& foot, glm::quat& rotation) const;

    // Cars: every model (meshes and handling), the cars in the world, and the player's.
    const std::vector<CarModelData>& carModels() const { return m_carModels; }
    // Frees the RAM copies of the car meshes that only the graphics card needs once
    // they're uploaded: wheels (front and rear), rims, flat tyres, calipers and the lighter near body
    // (about 10 MB a car). Keeps body, glass and bodyFar (dents and snow caps are
    // built from them). Returns the bytes freed. The one-model form is for a model
    // uploaded later (loaded on first spawn); out of range does nothing.
    size_t dropUploadedCarMeshes();
    size_t dropUploadedCarMeshes(int model);
    // Reads the handling file (vehicles/Handling.h) into the models and
    // retunes every car in the world. Returns false if it couldn't be read;
    // `report` gets any problems in it, one per line. Done once at start-up.
    bool reloadHandling(const std::string& path, std::string* report = nullptr);
    CarSystem& cars() { return *m_cars; }
    const CarSystem& cars() const { return *m_cars; }
    const CarFences& carFences() const { return *m_carFences; } // walkers' shapes round the drawn bodywork
    const Car* playerCar() const { return m_playerCar; }
    // The car the player last got out of (still where they left it), or nullptr.
    const Car* lastCar() const;
    // Ducked down behind the wheel (held): hard to see from outside, shots from the side hit the door.
    bool playerDucking() const { return m_playerCar && m_ducking; }
    // What the player's car's switches said since the last call (relay ticks, motors, "Stop first"): audio and HUD.
    std::vector<vehicles::ControlEvent> takeVehicleEvents();
    // Puts the player at the wheel of a new car here (for testing).
    void spawnPlayerInCar(int model, const glm::vec3& position, float yaw);
    // A semi (vehicle V2): the tractor with a trailer coupled behind, the player at the wheel.
    void spawnPlayerInRig(int tractorModel, int trailerModel, const glm::vec3& position, float yaw);
    Car* spawnRig(int tractorModel, int trailerModel, uint32_t paint, const glm::vec3& position, float yaw);
    // A new parked car standing on the ground at (x, z) (collision loaded there first). Missions' cars.
    // True once collision round `pos` is built (asks for it if not, without waiting): spawn there next frame
    // instead of waiting in spawnCar's preload.
    bool collisionWarm(const glm::vec3& pos, float radius);
    Car* spawnCar(int model, uint32_t paint, const glm::vec3& position, float yaw);
    // Puts the player at the wheel of this car, wherever they are.
    void putPlayerInCar(Car& car);
    // The police after the player: `stars` (1-5) as if somebody called it in, or 0 to call them off.
    void setWanted(int stars);
    void setNight(bool night) { m_cars->setNightLights(night); }
    // Where the driver's hips are in this car (world).
    glm::vec3 seatPosition(const Car& car) const;
    glm::quat seatRotation(const Car& car) const; // the way the driver faces (a machine's cab may swing)

    // Weapons and fighting. noise() is what pedestrian AI can read
    // (weapon drawn, aiming, shots fired and where).
    combat::Combat& combat() { return *m_combat; }
    const combat::Combat& combat() const { return *m_combat; }
    const combat::CombatNoise& noise() const { return m_combat->noise(); }
    // Traffic and people.
    TrafficSystem& traffic() { return *m_traffic; }
    const TrafficSystem& traffic() const { return *m_traffic; }
    PedestrianSystem& pedestrians() { return *m_peds; }
    const Occupants& occupants() const { return m_occupants; }
    const PedestrianSystem& pedestrians() const { return *m_peds; }
    // The living city (life/Life.h): the island's residents and their days. People on the
    // street are residents whose day puts them there (off: the population table's strangers).
    life::LifeSystem& life() { return *m_life; }
    const life::LifeSystem& life() const { return *m_life; }
    bool lifeEnabled = true;
    // What the residents remember of Teo (memory/Memory.h): saved with the game.
    memory::MemoryStore& memory() { return *m_memory; }
    // Teo bought something from the staff standing at `staffFeet`: they remember a customer.
    void noteCustomer(const glm::vec3& staffFeet);
    // His standing district by district, from what everyone remembers (memory/Social.h).
    const memory::Reputation& reputation() const { return *m_reputation; }
    const memory::MemoryStore& memory() const { return *m_memory; }
    // Where people Teo killed are mourned (candles, flowers, a vigil): memory/Revenge.h. Saved.
    memory::Memorials& memorials() { return *m_memorials; }
    const memory::Memorials& memorials() const { return *m_memorials; }
    // The clerk at `staffFeet` won't serve him (someone he wronged, or whose family he did).
    bool refusesService(const glm::vec3& staffFeet) const;
    // Tests and the dev menu: whoever most wants revenge comes for him now (ignoring the cooldown).
    // False if nobody near enough wants to.
    bool sendAvenger();
    // Who's come after him right now (pedestrian ids), and how many tries so far.
    const std::vector<uint32_t>& avengers() const { return m_avengerPeds; }
    int revengeTries() const { return m_revengeTries; }
    // Off: nobody comes for Teo by themselves (checks that stage their own fights; the dev menu's trigger still works).
    bool revengeEnabled = true;
    // Tests, the dev menu and screenshots: a memorial for a resident of the block at `at`, facing
    // `yaw`, as though they died here yesterday; `vigil`: their family and friends gather now.
    // Returns how many came (-1: nobody lives near enough to be mourned).
    int stageMemorial(const glm::vec3& at, float yaw, bool vigil);
    const std::vector<uint32_t>& mourners() const { return m_mourners; }
    // Living city L12 (life/Changes.h): tests and the dev menu: `resident`'s funeral now (killed
    // a week ago if they weren't dead), family and friends outside the church. Returns how
    // many came (-1: no church to hold it at).
    int holdFuneral(uint32_t resident);
    const std::vector<uint32_t>& funeralGoers() const { return m_funeralGoers; }
    // Living city L13 (memory/Feuds.h): residents' own feuds (neighbours, exes, family, work).
    // When two who are at odds meet in the street, it comes out: words, or blows. Saved.
    memory::FeudBook& feuds() { return *m_feuds; }
    const memory::FeudBook& feuds() const { return *m_feuds; }
    // A feud coming out right now (pedestrian ids, 0 none) and how it's going.
    struct FeudScene {
        uint32_t a = 0, b = 0;        // who started it, and who they went for
        uint32_t ra = 0, rb = 0;      // their resident ids
        int kind = 0;                 // memory::Clash
        int stage = 0;                // 0 walking over, 1 having it out, 2 over
        float time = 0.0f;
        int lines = 0;
    };
    const FeudScene& feudScene() const { return m_feudScene; }
    int feudClashes() const { return m_feudClashes; }
    // Tests and the dev menu: the two residents nearest Teo who are out in the street fall out
    // now (`blows`: it comes to fists). False if there aren't two residents about.
    bool stageFeud(bool blows);
    // The detectives' case files on Teo's crimes (investigation/Cases.h): saved with the game.
    investigation::Cases& cases() { return *m_cases; }
    const investigation::Cases& cases() const { return *m_cases; }
    // A photo of Teo posted from `where` (the phone's Squawk / Flexagram): open cases where he
    // wore the same clothes get a lead. Returns how many cases it touched.
    int reportSighting(const glm::vec3& where, const std::string& source);
    // Crime scenes being worked right now (tape, markers, detectives): investigation/Cases.h.
    const std::vector<investigation::CrimeScene>& crimeScenes() const;
    // Teo's homes' front doors (main sets these from the places he owns): with a warrant out,
    // detectives wait outside one.
    std::vector<glm::vec3> homeDoors;
    // Tests and the dev menu: a shooting at `at` already called in and gone quiet, so the
    // tape goes up and detectives come out on the next investigation step. Returns the case id.
    uint32_t stageCrimeScene(const glm::vec3& at);
    bool trafficEnabled = true;
    bool pedestriansEnabled = true;
    bool occupantsEnabled = true;   // people drawn sitting in the traffic (vehicles/Occupants.h)
    // Animals in the wild country, and the hunting that goes with them.
    wildlife::WildlifeSystem& wildlife() { return *m_wildlife; }
    const wildlife::WildlifeSystem& wildlife() const { return *m_wildlife; }
    hunting::Hunting& hunting() { return *m_hunting; }
    const hunting::Hunting& hunting() const { return *m_hunting; }
    bool wildlifeEnabled = true;
    float time() const { return m_time; } // game seconds (traffic lights run on this)
    void setTime(float t) { m_time = t; }
    // The date in the time travel game, YYYYMMDD (0: today). What people carry, say and are used to.
    int today = 0;
    // The time car doing something nobody has seen a car do: people react and drivers stop.
    void showOff(Shock kind, const glm::vec3& at, uint32_t source);
    // Since the last call: horns, and calls to the police.
    // Horns honked since the last call (each one is also a shocking event for the people near it).
    std::vector<HornEvent> takeHorns();
    // The player greets (or, `antagonize`, needles) the person in front of them;
    // a hothead needled twice squares up for a fight (shocking events, step 10).
    void shutSchoolRemarks();
    PedestrianSystem::Exchange playerSpeaks(bool antagonize);
    std::vector<PoliceCall> takePoliceCalls();
    // Every police call so far (the latest last).
    const std::vector<PoliceCall>& policeLog() const { return m_policeLog; }
    // A new incident number (for a crime the game itself notices, e.g. a robbery).
    uint32_t openIncident() { return newIncident(); }
    // A crime reported straight to the police (a bank's silent alarm).
    void reportCrime(uint32_t incident, const glm::vec3& where, const std::string& what);
    // Something the game noticed that people nearby react to next step (a door being
    // kicked in). A crime gets an incident (and the player's description) of its own.
    void disturb(Disturbance d);

    // The emergency services: police, ambulances, fire engines (services/Services.h).
    EmergencyServices& services() { return *m_services; }
    const EmergencyServices& services() const { return *m_services; }
    bool servicesEnabled = true;
    // Blood that just flew (shots, cuts, severed limbs...) for the gore drawing (gore/GoreView.h).
    std::vector<damage::BloodEvent> takeBloodEvents();
    // How bad things look around a spot: victims, dead, blood, dismemberment
    // (damage/Scene.h). For the police dispatcher's scene callouts and EMS.
    damage::SceneSeverity sceneSeverity(const glm::vec3& centre, float radius = 25.0f) const;

    // The player's health (0..100), and what happens when it runs out or the police catch you.
    float health() const { return m_health; }
    // Hits on the player since the last call, and where they came from (the HUD's damage arrows).
    std::vector<hud::Attack> takeAttacks() { return std::move(m_attacks); }
    // Tells the HUD about a hit (the game's own attacks call it; the dev menu's tests too).
    void noteAttack(const hud::Attack& a)
    {
        if (m_attacks.size() < 64)
            m_attacks.push_back(a);
    }
    bool wasted() const { return m_wastedTimer > 0.0f; }
    // Wasted: the world goes on and the camera stays on the body for as long as you like
    // (holdWhenWasted, set by the game; tests leave it off and wake up after 6 s).
    bool holdWhenWasted = false;
    bool wastedWaiting() const { return m_wastedTimer > 0.0f && m_wastedTimer <= kWakeFade && !m_waking && holdWhenWasted; }
    // 0..1: how black the screen is going out (wasted) and coming back (at the hospital).
    float wastedFade() const
    {
        if (m_wastedTimer > 0.0f && m_wastedTimer < kWakeFade && (m_waking || !holdWhenWasted))
            return 1.0f - m_wastedTimer / kWakeFade;
        const float since = float(m_time) - m_wokeAt;
        return since >= 0.0f && since < kWakeFade ? 1.0f - since / kWakeFade : 0.0f;
    }
    bool busted() const { return m_bustedTimer > 0.0f; }
    // Seconds since the player last fired or swung (heard by the city), and since they were last hurt (the score, music/).
    float sincePlayerShot() const { return m_time - m_lastShot; }
    float sinceHurt() const { return m_time - m_lastHurt; }
    // Traffic tickets written and bail set since the last call (dollars): the game takes
    // them out of the wallet and tells the record what it couldn't pay (services().record().paid()).
    int takeTickets() { return std::exchange(m_ticketsDue, 0); }
    int takeBail() { return std::exchange(m_bailDue, 0); }
    // How far over the limit the player is driving (mph), and the limit there (for the HUD).
    int mphOver() const { return m_drivingWatch.mphOver(); }
    int limitMph() const { return m_drivingWatch.limitMph(); }
    // Radio chatter and news since the last call ("911: shots fired", "Busted!").
    std::vector<std::string> takeMessages();
    // Teo calls 911 on his own phone (phone/Phone.h): 1 police, 2 ambulance, 3 fire.
    EmergencyServices::PhoneCallAnswer phone911(int kind);
    // The phone is in Teo's hand (not a hands-free call): at the wheel that's a ticket.
    bool playerOnPhone = false;
    // Lines for the police radio's voice since the last call.
    std::vector<RadioLine> takeRadio();
    // Officers' gunshots since the last call (for the sound).
    std::vector<glm::vec3> takeServiceShots();
    // Every blast since the last call (blastAt: car tanks, transformers, the B key), for the sound.
    struct Explosion {
        glm::vec3 position{0.0f};
        float radius = 0.0f, strength = 0.0f;
        bool vehicle = false; // a vehicle going up: its own torn panels, glass and trim fly (CrashSystem), no stand-ins
    };
    std::vector<Explosion> takeExplosions();
    // What a witness would say the player looks like right now.
    SuspectDescription describePlayer() const;
    // What the player looks like (clothes, hair), and what they have in their hands.
    const CharacterLook& playerLook() const { return m_playerLook; }
    void setPlayerLook(const CharacterLook& look) { m_playerLook = look; }
    // Something the player is carrying that people notice ("black duffel bag"; "" for nothing).
    void setCarrying(const std::string& item) { m_carrying = item; }
    const std::string& carrying() const { return m_carrying; }
    // Teo's equipment as a witness sees it (gear/GearSystem.h): a mask over his face
    // ("black ski mask"), something on his back, a tool in his hand ("" for none).
    void setGearLook(std::string mask, std::string carrying, std::string tool)
    {
        m_gearMask = std::move(mask);
        m_gearCarrying = std::move(carrying);
        m_gearTool = std::move(tool);
    }
    // Test helpers: set the nearest car on fire; knock the nearest person down hurt.
    bool igniteNearestCar(const glm::vec3& near, float reach = 60.0f);
    // The nearest car goes up in `seconds` (its tank cooking off: a vehicle blast). For pictures (--cook-off-at).
    bool cookOffNearestCar(const glm::vec3& near, float seconds, float reach = 60.0f);
    bool injureNearestPerson(const glm::vec3& near, float reach = 60.0f);
    // Test helper: somebody calls the police on the player (`stars`: how bad).
    void reportPlayer(int stars);

    // The player's body: cores, food, sleep, habits, sickness, injuries (body/Body.h).
    body::Body& body() { return *m_body; }
    const body::Body& body() const { return *m_body; }
    // Heals (or hurts, negative) the player's health bar.
    void changeHealth(float amount);
    bool bodyEnabled = true;
    // Dev menu: nothing can hurt or kill the player (gunfire, falls, crashes, animals, the body giving out).
    bool godMode = false;
    float blastAhead = 3.5f; // metres in front of Teo the B key's blast goes off (--blast-ahead)
    float blastChargeKg = 0.0f; // > 0: that blast is a high-explosive charge of this many kg TNT (--charge KG)
    std::optional<glm::vec2> blastSpot; // set: the B-key / --blast-at blast goes off here (x, z on the ground), not in front of Teo (--blast-spot X Z)

    // Hand-to-hand fighting (fight/FightSystem.h): punches, kicks, grapples,
    // brawls, disarms, dropped weapons.
    fight::FightSystem& fight() { return *m_fight; }
    const fight::FightSystem& fight() const { return *m_fight; }
    bool fightEnabled = true;
    // Dev menu and tests: a fight starts near the player.
    bool startStreetFight() { return m_fight->startStreetFight(*m_peds, m_player->feet(), 4.0f, 45.0f); }
    int startBrawl(int people) { return m_fight->startBrawl(*m_peds, m_player->feet(), people, 25.0f); }
    bool pickFight(uint8_t weapon) { return m_fight->pickFightWithPlayer(*m_peds, m_player->feet(), weapon, 35.0f); }

    // The city's own crews (city/CityServices.h): garbage trucks, sweepers, parking aides, tow trucks, the impound.
    city::CityServices& city() { return *m_city; }
    const city::CityServices& city() const { return *m_city; }
    std::vector<city::CityEvent> takeCityEvents() { std::vector<city::CityEvent> o; o.swap(m_cityEvents); return o; }
    bool cityEnabled = true;
    // Street dice (dice/DiceSystem.h): the games on the corners, and Teo's place in one.
    dice::DiceSystem& dice() { return *m_dice; }
    const dice::DiceSystem& dice() const { return *m_dice; }
    bool diceEnabled = true;
    // Dev menu, --dice and tests: a game near the player (0 = nowhere for one); somebody shouts "cops!".
    uint32_t startDiceGame(float reach = 90.0f, int wantStoop = -1);
    bool scatterDiceGame();
    // Random street events (encounters/Encounters.h): purse snatches, muggings, carjackings...
    encounters::EncounterSystem& encounters() { return *m_encounters; }
    const encounters::EncounterSystem& encounters() const { return *m_encounters; }
    bool encountersEnabled = false; // the game switches them on (checks that don't want strangers on their streets get none)
    bool encountersPaused = false; // a mission or a cutscene: nothing new starts (the game sets it every frame)
    // Dev menu, --encounter and the checks: one near Teo now (0 if there was nobody to stage it with).
    uint32_t startEncounter(encounters::Kind kind, uint64_t seed = 0);
    // Dev menu: a city crew to the player's block now (false if none could come).
    bool sendCityCrew(city::CrewKind kind);
    bool sendStreetVendor(city::VendorKind kind); // (dev menu, tests: whatever the hour and weather)
    // TV news (city/NewsCrews.cpp): a live truck to the nearest open story (or where you stand), and the
    // helicopter (over the chase if you're wanted, else over you). Dev menu and checks.
    bool sendNewsVan();
    bool sendNewsChopper();
    // Your car's wheels hitting potholes (city/): where, and how hard (0..1), since last taken.
    struct PotholeThump {
        glm::vec3 position{0.0f};
        float strength = 0.0f;
    };
    int potholeHits() const { return m_potholeHits; }
    const PotholeThump& lastPotholeThump() const { return m_lastThump; }
    // Dev menu: a tow truck for the nearest parked car (not yours) within 60 m.
    bool towNearestCar();
    void impoundAfterArrest();

    // Who has power (power/PowerGrid.h): substations, blackouts, the Blackout Sequence.
    // Breakable buildings: blown apart, rammed, falling down (destruction/).
    destruction::DestructionSystem& destruction() { return *m_destruction; }
    const destruction::DestructionSystem& destruction() const { return *m_destruction; }
    destruction::PropKnocks& propKnocks() { return *m_propKnocks; }
    int knockPropsNear(float radius); // knocks over the street furniture round Teo as a car would (dev, --knock-props)
    std::vector<destruction::PropKnockEvent> takePropKnockEvents() { return std::exchange(m_propKnockEvents, {}); }
    const destruction::PropKnocks& propKnocks() const { return *m_propKnocks; }
    // Summer S10: fire hydrants people have opened on a hot day.
    city::OpenHydrants& openHydrants() { return *m_openHydrants; }
    const city::OpenHydrants& openHydrants() const { return *m_openHydrants; }
    // Dev menu / --house-fire: a fire in the nearest breakable building's
    // nearest room (within `reach` m). False if there's none.
    bool setNearestBuildingOnFire(float reach, bool accelerant = false);
    // Hero structures (destruction/HeroSystem.h): cooling towers, stacks, water towers coming down.
    destruction::HeroSystem& heroes() { return *m_heroes; }
    const destruction::HeroSystem& heroes() const { return *m_heroes; }
    // Dev menu / --hero-collapse: bring down the nearest hero within `reach` m (falling toward the player). Its name or empty.
    std::string bringDownNearestHero(float reach);
    // Bridges and the El coming down (destruction/Spans.h).
    destruction::SpanSystem& spans() { return *m_spans; }
    const destruction::SpanSystem& spans() const { return *m_spans; }
    // Dev menu / --span-collapse: bring down the nearest bridge deck (bridge) or El bent within `reach` m. What, or empty.
    std::string bringDownNearestSpan(float reach, bool bridge);
    // Whole towers coming down (destruction/Skyscrapers.h).
    destruction::SkyscraperSystem& skyscrapers() { return *m_skyscrapers; }
    const destruction::SkyscraperSystem& skyscrapers() const { return *m_skyscrapers; }
    // The tower nearest the player: "whole", "corner", "side" or "slot" (see bringDownNearest).
    std::string bringDownNearestSkyscraper(float reach, const std::string& how, int storey = -1);
    // Dev / screenshots: a high-explosive charge of `kg` on the ground at p,
    // then the city's response to the crater at `stage` (0 open .. 3 patched).
    std::string blowCraterAt(glm::vec2 p, float kg, int stage);
    // The nearest framed building (offices, towers, flats over shops) catches on storey `floor`.
    bool setNearestTowerOnFire(float reach, int floor);
    // A charge at the kerb in front of the nearest tall framed building with a
    // street face (for facade shots). Empty when there's none within reach.
    std::string blowFacadeNear(float kg, float reach, glm::vec3* charge = nullptr, glm::vec3* facing = nullptr);
    // Gas stations: spills, pool fires, propane cylinders, the bulk tank (fuel/).
    fuel::FuelSystem& fuel() { return *m_fuel; }
    // kW/m² of radiant heat at p from every fire: fuel pools, jets and fireballs, burning cars and buildings.
    // `skipCar`: leave that burning car's own flames out (what it does to itself is its fire's business).
    float fireHeatAt(const glm::vec3& p, uint32_t skipCar = 0) const;
    const fire::FireHeat& fireHeat() const { return m_fireHeat; }
    // Lamps burst by the heat since the last call (car id, corner: fire::HeatExposure::kCornerAt, car frame in half
    // extents): for the pop and its little burst.
    std::vector<std::pair<uint32_t, int>> takeLampPops() { std::vector<std::pair<uint32_t, int>> o; o.swap(m_lampPops); return o; }
    const fuel::FuelSystem& fuel() const { return *m_fuel; }
    // Dev menu / --pump-fire: knock over the nearest pump with its valve failed and light it. Station or -1.
    int setNearestPumpOnFire(float reach);
    // What happened at the gas stations since the last call (sounds, messages).
    std::vector<fuel::FuelEvent> takeFuelEvents();
    // Kaskaw Point's Unit 0 (nuclear/): the meltdown, the plume, the fallout.
    bool hasReactor() const { return m_reactor != nullptr; }
    nuclear::Reactor& reactor() { return *m_reactor; }
    const nuclear::Reactor& reactor() const { return *m_reactor; }
    std::vector<nuclear::ReactorEvent> takeReactorEvents();
    // The player's radiation: dose so far (Sv) and the rate where they stand (Sv/h).
    float radiationDose() const { return m_dose; }
    float radiationRate() const { return m_doseRate; }
    // "E: open the emergency cooling valve" at Unit 0's annex door, or empty.
    std::string reactorPrompt() const;
    // Kaskaw's weather (weather/): regimes, storm cells, lightning, the ground's water.
    // Winter S3: the tracks in the snow (for drawing, hunting and the checks).
    const weather::SnowTracks& snowTracks() const { return m_tracks; }
    weather::SnowTracks& snowTracks() { return m_tracks; }
    // Lays a sample of every kind of track in the snow round `centre` (screenshots, the dev menu).
    void demoTracks(const glm::vec3& centre);
    weather::WeatherSystem& weather() { return *m_weather; }
    const weather::WeatherSystem& weather() const { return *m_weather; }
    // Storm damage (weather/StormDamage.h): trees, poles and wires the wind brings down.
    weather::StormDamage& stormDamage() { return *m_storm; }
    const weather::StormDamage& stormDamage() const { return *m_storm; }
    // Flash floods (SD4): the water lying round the player.
    // (made on the first step: a game that starts paused, e.g. --menu pause, has none yet)
    bool hasFloods() const { return m_floods != nullptr; }
    weather::FloodField& floods() { return *m_floods; }
    const weather::FloodField& floods() const { return *m_floods; }
    // Cars whose engines drowned since the last call (sucked water in: hydrolock).
    std::vector<uint32_t> takeDrownedEngines() { std::vector<uint32_t> v; v.swap(m_drownedEngines); return v; }
    // How much of a car's cabin is full of water (0..1).
    float carFlooded(uint32_t carId) const { const auto it = m_carFlooded.find(carId); return it == m_carFlooded.end() ? 0.0f : it->second; }
    // What the storms did since the last call (sounds, sparks, messages).
    std::vector<weather::StormEvent> takeStormEvents() { return std::exchange(m_stormEvents, {}); }
    // Tornado touchdowns, warnings and sirens since the last call (the phone's alerts, the HUD, the sounds).
    // Lightning: the player's key among strike targets (people are keyed by Pedestrian::id).
    static constexpr uint64_t kPlayerStrikeKey = 0xFFFFFFFFFFull;
    std::vector<weather::TornadoEvent> takeTornadoEvents() { return std::exchange(m_tornadoEvents, {}); }
    bool stormDamageEnabled = true;
    // Fallen trees lying across a road, as traffic sees them (stalled obstacles to go round).
    void stormObstacles(std::vector<TrafficObstacle>& out) const;
    // The clouds you can fly through (weather/CloudSky.h): in cloud? can the spotter see the ground?
    weather::CloudSky& clouds() { return m_clouds; }
    const weather::CloudSky& clouds() const { return m_clouds; }
    // The lake and sea's waves (water/): what boats, swimmers and the picture all read.
    // Ice on the lake, the harbours, the river (winter S5).
    const weather::ColdState& bodyCold() const { return m_cold; } // winter S6
    bool sheltered() const { return m_sheltered; }
    // Is this spot indoors (a building's room the game knows: the towers' floors, the places)?
    // Set by the game (main.cpp); with none, only a roof overhead counts (coveredAt).
    std::function<bool(const glm::vec3&)> indoorsAt;
    // Under cover: indoors, or a roof, a bridge, an awning overhead. No rain or snow reaches it,
    // and nothing prints in snow there (footprints, a body's shape, tyres).
    bool coveredAt(const glm::vec3& p) const;
    weather::LakeIce& lakeIce() { return *m_ice; }
    const weather::LakeIce& lakeIce() const { return *m_ice; }
    // "Danger: thin ice" signs along the shore next to the ice (kept up to date with it).
    const std::vector<weather::IceCamp>& iceSigns() const { return m_iceSigns; }
    water::WaterSystem& water() { return *m_water; }
    const water::WaterSystem& water() const { return *m_water; }
    // Where the waves are worked out in most detail (the camera); the player's feet by default.
    void setWaterFocus(glm::vec3 p) { m_waterFocus = p; m_waterFocusSet = true; }
    // Boats (water/Boats.h): the ones in the water and the player's, if aboard one.
    water::BoatSystem& boats() { return *m_boats; }
    const water::BoatSystem& boats() const { return *m_boats; }
    const water::Boat* playerBoat() const { return m_playerBoat; }
    // Walking about on a boat's deck (boats B1), or climbing aboard one from the water.
    const water::Boat* deckBoat() const { return m_boats->byId(m_deckBoatId); }
    // At the helm of this boat, wherever the player is.
    void putPlayerInBoat(water::Boat& boat);
    // Teo's boats (every one he has taken the helm of) in the save's "boats" block (save/GameSave.cpp):
    // each kept where he left it, tied up, at anchor or adrift; aboard at the helm if he saved there.
    void saveBoats(std::ostream& f) const;
    bool loadBoatLine(const std::string& line);
    void clearOwnedBoats(); // a new game or a load: his boats go back to their slips (or away)
    void finishBoatLoad();  // after the player is placed
    // The marina's boats tied up along Navel Pier's south side (empty on a map without the pier).
    const std::vector<water::Boat*>& marinaBoats() const { return m_marina; }
    const std::vector<water::Boat*>& harbourBoats() const { return m_harbour; }
    // A boat of this model in open water just off the end of Navel Pier, heading out (--boat MODEL),
    // or the marina's own if one of that model is tied up there. Null on a map without the pier.
    water::Boat* boatOffPier(int model);
    // Boats out on the lake round the player (water milestone 3): fishermen, cruisers, a tug,
    // the water taxi, now and then a police RIB, each with its own helmsman wandering between
    // deep-water waypoints. Off by default (the checks); the game turns it on.
    bool boatTrafficEnabled = false;
    static constexpr int kMaxBoatTraffic = 4;
    size_t boatTrafficCount() const { return m_boatTraffic.size(); }
    // A boat within reach to board with F ("F: take the Gannet 21 Dual"), or empty.
    const std::string& boatPrompt() const { return m_boatPrompt; }

    // Boats through the year (water/BoatSeasons.h; vvslov 01-02): every slip the marina and the harbours
    // fill is a berth with its own season. Out of it (and whenever ice is in the berth) the boat isn't in
    // the water: a trailerable one stands on its trailer in the harbour's winter yard, the big ones are
    // laid up away. Teo's own boats never freeze in: the harbour hauls them out onto a trailer in the
    // yard and tells him. Changes happen where nobody is looking (or all at once when the date jumps).
    bool boatSeasonsEnabled = true;
    struct Berth {
        int model = 0;
        glm::vec3 at{0.0f};
        float yaw = 0.0f;
        uint64_t seed = 0;
        water::BoatCalendar calendar;
        int group = 0;               // 0 Navel Pier's marina, 1 a coast pier, 2 out of town
        int yard = -1;               // the winter yard it goes to (-1: none near)
        water::Boat* boat = nullptr; // in the water now
        int stored = -1;             // on its trailer in the yard: index into storedBoats()
        uint32_t ownedBy = 0;        // Teo's (his save's uid): he looks after it, the season doesn't
    };
    // A boat on its trailer, wherever the trailer is (a winter yard; behind a pickup). Drawn and felt only
    // near the player: the trailer a parked car, the boat held on its bunks.
    struct StoredBoat {
        int model = 0;
        int berth = -1;          // the berth it came from (-1: none)
        uint32_t uid = 0;        // Teo's boat (0: an owner's)
        glm::vec3 at{0.0f};      // the trailer (car position) and its heading
        float yaw = 0.0f;
        int yard = -1;
        int spot = -1;           // its place in the yard's rows
        float flood = 0.0f;      // (Teo's: the water still in it, as a share)
        glm::vec3 home{0.0f};    // Teo's: the slip it came from
        float homeYaw = 0.0f;
        bool haveHome = false;
        uint32_t trailer = 0;    // the trailer's car id while it's out (0: packed away)
        water::Boat* boat = nullptr;
    };
    struct BoatYard {
        std::string name;        // "Navel Pier winter yard"
        glm::vec2 centre{0.0f};
        struct Spot {
            glm::vec3 at{0.0f};
            float yaw = 0.0f;
            int taken = -1;      // storedBoats() index
        };
        std::vector<Spot> spots;
    };
    const std::vector<Berth>& berths() const { return m_berths; }
    const std::vector<StoredBoat>& storedBoats() const { return m_stored; }
    const std::vector<BoatYard>& boatYards() const { return m_yards; }
    // The trailer the yards use (the Tollgate Slipway 24), or -1 where its pack isn't there: then the
    // trailerable boats are laid up away too.
    int boatTrailerModel() const;
    static inline int boatTrailerOverride = -2; // the checks: another catalogue car stands in for it (-2: look it up)
    // Works out which boats belong in the water today and moves the rest (run every couple of game seconds
    // by step; `snap` moves them all now, in sight or not: a new game, a jump in the date, the checks).
    void stepBoatSeasons(glm::vec3 me, bool snap = false);
    // The nearest yard to a point and a free spot in it (-1: none with room).
    int freeYardSpot(glm::vec2 near, int& spot) const;

    // Bikes (fleet F1, bikes/Bikes.h): share bikes in their docks along the city's sidewalks, any
    // bike lying about, and the player's while riding one.
    bikes::BikeSystem& bikes() { return *m_bikes; }
    const bikes::BikeSystem& bikes() const { return *m_bikes; }
    const bikes::Bike* playerBike() const { return m_playerBike; }
    bikes::Bike* playerBike() { return m_playerBike; }
    void putPlayerOnBike(bikes::Bike& bike);
    // A bike of this model on the ground just ahead of the player, ready to ride (--bike MODEL).
    bikes::Bike* bikeNearPlayer(int model);
    // A share-bike dock: a row of bays on the sidewalk, the kiosk at the low end.
    struct BikeDock {
        glm::vec3 position{0.0f}; // the middle of the rail, on the sidewalk
        float yaw = 0.0f;         // the way docked bikes point (into the dock)
        int bays = 8;
        uint64_t id = 0;
        // Each bay: the model of the bike locked in it (-1 = empty), and that bike once it is real.
        // A dock's bikes only become physics bodies with the player close by; until then they are
        // drawn where they stand (bikeAt) and nothing else in the world feels them.
        std::vector<int> bayModel;
        std::vector<bikes::Bike*> bayBike;
        bool corral = false;      // a scooter corral (painted box, lock-to rail) rather than a bike dock
        bool motos = false;       // motorbikes parked along the kerb on their stands (F3): no rail, no box, take one with F
        float spacing = 0.8f;     // m between bays
        glm::vec3 bayPosition(int bay) const { return position + glm::vec3(float(bay) * spacing, 0.0f, 0.0f); }
    };
    const std::vector<BikeDock>& bikeDocks() const { return m_bikeDocks; }
    static constexpr float kCorralSpacing = 1.3f; // m between scooters in a corral (parked nose to tail along the kerb)
    // A bike within reach to take with F ("F: ride the Lake Cycle"), or empty.
    const std::string& bikePrompt() const { return m_bikePrompt; }
    // What bikes did lately, for the sound: each with a running number, so a listener plays each once.
    struct NumberedBikeEvent { uint64_t number = 0; bikes::BikeEvent event; };
    const std::vector<NumberedBikeEvent>& bikeEvents() const { return m_bikeEvents; }
    bool bikeDocksEnabled = true;

    // Aircraft (fleet F6 on, aircraft/Aircraft.h): parked, flown by the player, walked through.
    aircraft::AircraftSystem& aircraft() { return *m_aircraft; }
    const aircraft::AircraftSystem& aircraft() const { return *m_aircraft; }
    // The one the player is flying (in its captain's seat), sitting in, or walking about in (null: none).
    const aircraft::Aircraft* playerAircraft() const { return m_aircraft->find(m_pilotAircraft); }
    aircraft::Aircraft* playerAircraft() { return m_aircraft->find(m_pilotAircraft); }
    const aircraft::Aircraft* seatAircraft() const { return m_aircraft->find(m_seatAircraft); }
    const aircraft::Aircraft* cabinAircraft() const { return m_aircraft->find(m_cabinAircraft); }
    // How far the aircraft he's in (standing or seated in its cabin) has carried him since the last call
    // (world -> world, and its heading change): the camera moves with it. False if it hasn't.
    bool takeCabinCarry(glm::mat4& move, float& turn)
    {
        const bool any = m_cabinCarried;
        move = m_cabinCarry;
        turn = m_cabinCarryTurn;
        m_cabinCarry = glm::mat4(1.0f);
        m_cabinCarryTurn = 0.0f;
        m_cabinCarried = false;
        return any;
    }
    const std::string& aircraftSeat() const { return m_seatName; }
    // Riding in an aircraft's seat other than the pilot's (hands in his lap).
    bool aircraftPassenger() const { return m_seatAircraft != 0 && m_pilotAircraft == 0 && m_player->state() == Player::State::InCar; }
    // Parked on its wheels at `ground` (x, z; the height is found), nose toward `yaw` (radians, 0 = +Z). Null if
    // the model's pack isn't here.
    aircraft::Aircraft* parkAircraft(int model, glm::vec2 ground, float yaw);
    // Parked at a gate: its nose wheel's axle on the stand's stop point (x, z), heading along `facing` (the
    // way the nose points, x, z). Door shut until someone opens it; doorWorld() says where it is.
    aircraft::Aircraft* parkAtStand(int model, glm::vec2 noseWheel, glm::vec2 facing);
    // The crew's pilot takes it on this flight: doors shut, pushed back, taxied out, flown, landed and taxied
    // in (a plan's pushback/taxiOut/taxiIn points, aircraft/Pilot.h). False if it can't go (wrecked, or Teo has
    // the controls).
    bool startFlight(aircraft::Aircraft& a, const aircraft::FlightPlan& plan);
    // The aircraft that have taxied in to their plan's arrival stand since the last call (once each).
    std::vector<aircraft::AircraftSystem::Arrival> takeAircraftArrivals() { return std::exchange(m_aircraftArrivals, {}); }
    // In the captain's seat of this aircraft, wherever the player was.
    void putPlayerInCockpit(aircraft::Aircraft& a);
    // Sat down in a named seat ("seat_lounge") of this aircraft, wherever the player was.
    void seatPlayerInAircraft(aircraft::Aircraft& a, const std::string& seat);
    // Standing in its cabin at a point (aircraft frame).
    void standPlayerInAircraft(aircraft::Aircraft& a, const glm::vec3& local, float yaw);
    // "F: take the captain's seat", or empty.
    const std::string& aircraftPrompt() const { return m_aircraftPrompt; }
    // Walking about inside a road vehicle (vehicles/WalkIn.h): the cabins, the vehicle he's walking, sitting or
    // lying in (null: none), what F would do there, and how far a camera ray gets before that vehicle's walls.
    const WalkIn& walkIn() const { return *m_walkIn; }
    const Car* walkInCar() const;
    bool walkInDriverHas(const Car& car) const; // a driver has its wheel while Teo walks about (Y, TrafficSystem::adopt)
    const std::string& walkInPrompt() const { return m_walkPrompt; }
    float walkInCameraRay(const glm::vec3& from, const glm::vec3& to) const;
    // Sitting or lying in one of its places (its plan's spot index; -1: not).
    int walkInSpot() const { return m_walkSpot; }
    // The crew's pilot (aircraft/Pilot.h) flies it for you: a tour round Kaskaw, over every town and the city,
    // round and round until you take the controls (sit in the captain's seat) or ask to land. Picks up from
    // wherever it is; the plan carries on when you hand the controls back.
    void askPilot(aircraft::Aircraft& a);
    // The sightseeing tour from where this aircraft is: Shy Town and every town, in order round the island.
    aircraft::FlightPlan tourPlan(const aircraft::Aircraft& a) const;
    // Out of a small aircraft's door onto the ground (one you can't stand up in).
    void climbOutOfAircraft(aircraft::Aircraft& a);
    // The parked small aircraft whose door the player stands at (F climbs aboard), or null.
    aircraft::Aircraft* aircraftToBoard();
    // By the sill inside a cabin boarded up its own ladder, parked with the door open (F climbs down).
    bool atLadderTop(const aircraft::Aircraft& a) const;
    // Excavators (city/Excavators.cpp): the one he's climbing into, working or climbing out of.
    const ExcavatorRide& excavatorRide() const { return m_ride; }
    bool inExcavator() const { return m_ride.phase != ExcavatorRide::Phase::None; }
    // Getting in or out of a car: under way (the wheel isn't his yet, or any more).
    bool boarding() const { return m_board.phase != CarBoarding::Phase::None; }
    bool walkingToCar() const { return m_board.phase == CarBoarding::Phase::Walk; }
    // Off in tests (Simulation::deterministic) unless a check turns it on: in and out at once.
    bool animatedBoarding = true;
    // At a cab door ("F: climb into the Cattypillar 320"), or empty.
    const std::string& excavatorPrompt() const { return m_excavatorPrompt; }
    // Just in a working machine (its first ten seconds at the controls): its levers' keys (CarModelData::leverNames).
    const std::string& machinePrompt() const { return m_machinePrompt; }
    // Sets one down `ahead` metres in front of the player, facing across his path (--excavator, dev menu).
    uint32_t parkExcavatorAhead(float ahead = 9.0f);
    // Climbs straight into this one (from wherever he stands: the climb walks him to the door).
    void climbIntoExcavator(uint32_t id) { startExcavatorRide(id); }
    // The hour (0..24) the weather plays to: storms build in the afternoon, fog at dawn.
    void setHourOfDay(float hour) { m_hourOfDay = hour; }
    float hourOfDay() const { return m_hourOfDay; }
    // Rebuilding what was wrecked + the city's own building work (construction/).
    construction::ConstructionSystem& construction() { return *m_construction; }
    const construction::ConstructionSystem& construction() const { return *m_construction; }
    std::vector<construction::ConstructionEvent> takeConstructionEvents() { return std::exchange(m_constructionEvents, {}); }
    // After a load: lots that are mid-rebuild come off the map again.
    void applyConstructionLots();
    // Dev menu / tests: the nearest site within `reach` m jumps to its next stage. False if none.
    bool finishNearestConstructionStage(float reach);
    // Dev / --rebuild / tests: wreck the nearest breakable building (within
    // `reach` m) and start its rebuild at `stage` (construction::Stage). Site id or 0.
    uint32_t startRebuildNear(float reach, int stage);
    // Same for the nearest gas station (within `reach` m of its forecourt). Site id or 0.
    uint32_t startGasRebuildNear(float reach, int stage);
    // City chunks whose meshes must be built again (a building left them): main.cpp's WorldStreamer.
    std::vector<redline::ChunkCoord> takeChunkRebuilds() { return std::exchange(m_chunkRebuilds, {}); }
    // The world's collision there is built again (e.g. felled trees' trunks
    // gone); collisionRebuilding says while that is still on its way.
    void rebuildCollisionAround(glm::vec2 lo, glm::vec2 hi) { rebuildChunksAround(lo, hi); }
    bool collisionRebuilding(glm::vec2 p) const;
    power::PowerGrid& grid() { return *m_grid; }
    const power::PowerGrid& grid() const { return *m_grid; }
    // Being seen or not (stealth/Stealth.h): detection meters, takedowns, hiding.
    stealth::Stealth& stealth() { return *m_stealth; }
    const stealth::Stealth& stealth() const { return *m_stealth; }
    // How much daylight there is (1 noon .. 0 night): the game sets it from the sky.
    void setDaylight(float d) { m_daylight = d; }
    float daylight() const { return m_daylight; }
    bool stealthEnabled = true;
    // Sparks from substations this last moment (for drawing): where, and when.
    const std::vector<std::pair<glm::vec3, float>>& powerSparks() const { return m_powerSparks; }

    redline::physics::PhysicsWorld& physics() { return *m_physics; }
    // Called every fixed step just before physics runs (things the game moves
    // by hand, such as lift cars, move their bodies here). Gets the step's seconds.
    std::function<void(float)> beforePhysicsStep;
    const redline::physics::PhysicsWorld& physics() const { return *m_physics; }
    const World& world() const { return *m_world; }
    redline::physics::CollisionStats collisionStats() const { return m_collision->stats(); }
    const redline::physics::HumanoidRig& rig() const { return m_rig; }

private:
    void noteCarDamage(Car& car, bool hurtDriver);
    void step(const SimInput& input);
    void getInOrOut(bool instant = false); // instant: thrown out, wasted, a mission's teleport
    void lookAround(const SimInput& input); // traffic and people: their step
    uint32_t newIncident() { return ++m_incident; }
    void serviceStep(const std::vector<Disturbance>& seen);
    void respawnAt(StationKind kind, const char* what);
    void goDown(const std::string& why); // health ran out: WASTED
    void stepBody(const SimInput& input);
    void stepStealth(const SimInput& input);
    void stepPayphone(const SimInput& input);
    std::string m_payphonePrompt;
    glm::vec3 m_payphoneAt{0.0f};
    bool m_payphoneNear = false;
    float m_payphoneScan = 0.0f, m_payphoneBusyUntil = 0.0f;
    void stepPower(const SimInput& input);
    // Storm damage (weather/StormDamageSim.cpp): falls, their colliders, dark streets, live wires.
    void stepStormDamage();
    std::unique_ptr<weather::StormDamage> m_storm;
    std::vector<weather::StormEvent> m_stormEvents;
    std::unordered_map<uint32_t, JPH::BodyID> m_stormBodies; // fallen trees and poles lying in the way
    std::vector<std::pair<glm::vec2, glm::vec2>> m_stormRebuilds;
    float m_stormRebuildIn = 0.0f;
    uint32_t m_stormOutages = 0;
    float m_stormShock = 0.0f;
    std::vector<weather::TornadoEvent> m_tornadoEvents;
    // Hail (SD3): stones owed to each car (fractions), the cars whose dents changed, the top of each car model.
    std::unordered_map<uint32_t, float> m_hailAcc;
    std::unordered_set<uint32_t> m_hailDirty;
    std::vector<weather::CarTop> m_carTops;
    float m_hailFlush = 0.0f, m_hailOnMe = 0.0f, m_hailShockIn = 0.0f, m_hailGlassIn = 0.0f, m_tornadoBuildIn = 0.0f;
    uint32_t m_hailRng = 0x4A11u;
    std::unique_ptr<weather::FloodField> m_floods;
    std::unique_ptr<water::WaterSampler> m_floodWater; // the sea, or a flood's water where it is deeper
    std::unordered_map<uint32_t, float> m_carFlooded;
    std::unordered_map<uint64_t, glm::vec4> m_floodBlocks;
    std::vector<uint32_t> m_drownedEngines;
    std::unordered_set<uint32_t> m_hydrolocked; // cars whose engines drowned (for good)
    float m_floodMessIn = 0.0f;
    void stepFloods();
    std::unordered_map<uint32_t, float> m_tornadoKnocked; // pedestrian id -> game time knocked down by the wind
    float m_tornadoShockIn = 0.0f, m_tornadoHurt = 0.0f;
    void stepTornadoes();
    void stepLightning();
    void stepHail();
    // Rounds that hit boats (holes), and what the player's boat is doing about it (water milestone 4).
    void stepBoatDamage();
    // Winter S2: the road under every car's tyres (wet, snow, slush, black
    // ice) as grip and drag for the physics, before each step.
    void stepRoadGrip();
    void stepAmphibians(const redline::physics::DriverInput& drive); // an amphibious truck in the water: vehicles/Amphibian.h
    // Winter S5: the ice's collision round the player, what stands on it (and
    // breaks through), cold water, climbing out of a hole.
    void stepIce(const SimInput& input);
    void stepBodyCold();
    void updateIceCollision(bool force);
    bool onLakeIce(const glm::vec3& p, float above = 0.35f) const; // standing (or a tyre) on solid ice at p
    bool pavedAt(glm::vec2 p) const;
    // What is underfoot: 0 a road strip, 1 a city block (pavements, lots,
    // plazas), 2 open ground (fields, woods, verges).
    int groundKindAt(glm::vec2 p) const;
    // Winter S3: tyre tracks, footprints, animal tracks and body prints in the snow.
    void stepSnowTracks();
    void stepCarSnow(); // winter look: snow piling up on cars and blowing off them (weather/CarSnow.h)
    weather::TrackGround trackGroundAt(const glm::vec3& p, bool roofCheck = true) const; // (roofCheck false: indoors only, for the many tyres)
    glm::vec3 groundNormalAt(glm::vec2 p) const;
    weather::SnowTracks m_tracks;
    std::unordered_map<uint32_t, float> m_trackPhase;   // footfalls: the stride phase each walker was at
    std::unordered_map<uint32_t, float> m_trackStride;  // animals: metres since the last footfall
    std::unordered_map<uint32_t, glm::vec3> m_trackLast; // animals: where they were last step
    std::unordered_set<uint32_t> m_trackBodies;         // people already printed lying in the snow
    bool m_playerPrinted = false;
    float m_trackPrune = 0.0f;
    void stepFight(const SimInput& input, bool grab, bool afterPhysics);
    void applyFight(const fight::FightEvents& ev);
    std::unique_ptr<fight::FightSystem> m_fight;
    float m_lastAssault = -100.0f;
    uint32_t m_assaultIncident = 0;
    bool m_fightGrab = false;
    std::unique_ptr<power::PowerGrid> m_grid;
    std::unique_ptr<city::CityServices> m_city;
    std::vector<city::CityEvent> m_cityEvents;
    void stepCity(const SimInput& input);
    std::unique_ptr<dice::DiceSystem> m_dice;
    dice::DiceInput m_diceIn;
    dice::DiceContext diceContext();
    void readDice(SimInput& input); // (dice/DiceSim.cpp)
    void stepDice();
    std::unique_ptr<encounters::EncounterSystem> m_encounters;
    encounters::EncounterInput encounterInput(const SimInput& input) const; // (encounters/EncounterSim.cpp)
    void stepEncounters(const SimInput& input);
    bool m_encounterCarrying = false; // we set m_carrying (a bag that isn't his)
    void stepMemory();
    void stepInvestigation();
    float m_caseTick = 0.0f;
    size_t m_caseCursor = 0;  // m_policeLog entries looked at
    double m_caseHour = -1.0; // last game hour the detectives worked
    std::unique_ptr<std::vector<investigation::CrimeScene>> m_scenes;
    std::vector<uint32_t> m_scened;       // case ids that have had a scene
    std::vector<uint32_t> m_sketchSpotted; // officers who've already looked twice at him
    uint32_t m_stakeout = 0;              // the detectives' unit waiting at his door
    float m_stakeoutAt = -1e9f;           // when they last went
    void stepScenes(const glm::vec3& feet);
    float m_memoryTick = 0.0f, m_forgetTick = 0.0f, m_reputationTick = 0.0f;
    double m_lastGossip = -1.0;
    std::unique_ptr<destruction::DestructionSystem> m_destruction;
    std::unique_ptr<destruction::PropKnocks> m_propKnocks;
    std::unique_ptr<city::OpenHydrants> m_openHydrants;
    float m_hydrantTimer = 0.0f;
    void stepPropKnocks();
    std::vector<destruction::PropKnockEvent> m_propKnockEvents;
    std::unique_ptr<destruction::HeroSystem> m_heroes;
    std::unique_ptr<destruction::SpanSystem> m_spans;
    std::unique_ptr<destruction::SkyscraperSystem> m_skyscrapers;
    float m_towerFireFeed = 0.0f; // seconds till tower fires next weaken the frames
    std::vector<redline::ChunkCoord> m_chunkRebuilds;
    void makeDestruction();
    void forwardChunkRebuilds();
    void stepDestruction();
    std::unique_ptr<fuel::FuelSystem> m_fuel;
    std::vector<fuel::FuelEvent> m_fuelEvents;
    float m_fuelFlameTimer = 0.0f;
    float m_fuelHeatTimer = 0.0f;
    std::vector<std::pair<uint32_t, int>> m_fuelFireIds; // services' fire id -> station
    std::vector<uint32_t> m_fuelCarsLit;                 // cars a burning spill already set alight
    void stepFuel(const std::vector<CrashEvent>& crashes);
    // Radiant heat from every fire (fire/FireHeat.h): cars near a fire char on the side facing it and in the end
    // catch; Teo and the people round it take the heat (stepFireHeat, each step).
    fire::FireHeat m_fireHeat;
    fire::HeatExposure m_heatSoak;
    float m_heatSoakTimer = 0.0f;
    std::vector<std::pair<uint32_t, int>> m_lampPops; // (car, corner: fire::HeatExposure::kCornerAt): lamps the heat burst
    void stepFireHeat();
    std::unique_ptr<nuclear::Reactor> m_reactor;
    std::unique_ptr<weather::WeatherSystem> m_weather;
    weather::CloudSky m_clouds;
    std::unique_ptr<water::WaterSystem> m_water;
    std::unique_ptr<weather::LakeIce> m_ice;
    struct IceBody {
        JPH::BodyID body;
        uint64_t signature = 0;
        uint32_t version = 0;
    };
    // Construction sites near the player, solid as drawn (ConstructionView::siteMesh): one static mesh body each.
    struct SiteBody {
        JPH::BodyID body;
        uint32_t version = 0;
        int step = -1;
    };
    std::unordered_map<uint32_t, SiteBody> m_siteBodies; // by site id
    struct CrewCone {
        JPH::BodyID body;
        Moving motion;
    };
    std::map<std::pair<uint32_t, int>, CrewCone> m_crewCones; // by (crew, cone)
    void syncCrewCones(const glm::vec3& me);
    void clearCrewCones();
    void updateSiteCollision(const glm::vec3& me);
    void clearSiteCollision();
    std::unordered_map<uint64_t, IceBody> m_iceBodies; // 64 m squares of ice you can stand on, round the player
    float m_iceTimer = 0.0f;
    std::vector<weather::IceCamp> m_iceSigns;
    uint32_t m_iceSignsVersion = 0;
    float m_iceSignsTimer = 0.0f;
    float m_iceTalk = 0.0f;      // seconds till the next "the ice is cracking" line
    float m_climbOut = 0.0f;     // s spent hauling out over a hole's edge
    float m_coldWater = 0.0f;    // s in cold water (cold shock, then the cold taking hold)
    // Winter S6: Teo's body in the cold (weather/BodyCold.h).
    weather::ColdState m_cold;
    int m_toldHeat = 0;     // summer S10: heat exhaustion / stroke told
    float m_shadeCheck = 0.0f;
    bool m_shaded = false;
    float m_shelterCheck = 0.0f;
    bool m_sheltered = false;
    int m_toldChill = 0;        // 1 cold, 2 shaking, 3 hypothermic
    bool m_toldFrost = false;
    bool m_toldCold = false;
    std::unique_ptr<water::SeaSampler> m_sea; // the sea as the swimmer feels it
    std::unordered_map<uint32_t, vehicles::AmphibianState> m_amphibians; // by car id, while one's in the water
    // Into and out of the water (water milestone 5): after the physics step.
    void stepSwimming(const SimInput& input);
    bool m_toldBreath = false;
    std::unique_ptr<water::BoatSystem> m_boats;
    water::Boat* m_playerBoat = nullptr;
    // Boats B1: the boat whose deck the player is standing on, and the one they're climbing aboard (ids).
    uint32_t m_deckBoatId = 0, m_climbBoatId = 0;
    void stepDeck();
    void standUpFromHelm();
    std::vector<water::Boat*> m_marina;
    std::vector<water::Boat*> m_harbour; // tied up at the coast piers (placeHarbours)
    struct PendingBoat {
        uint32_t uid = 0;
        int model = -1;
        glm::vec3 at{0.0f}, home{0.0f};
        float yaw = 0.0f, homeYaw = 0.0f, flood = 0.0f;
        bool haveHome = false, aboard = false;
        std::string lie; // "tied", "anchor", "adrift"
    };
    std::vector<PendingBoat> m_pendingBoats;
    uint32_t m_nextBoatUid = 1;
    // Boats through the year (stepBoatSeasons).
    std::vector<Berth> m_berths;
    std::vector<StoredBoat> m_stored;
    std::vector<BoatYard> m_yards;
    float m_seasonTimer = 0.0f;
    float m_seasonDay = -1000.0f;  // the date the berths were last worked out for
    float m_seasonSettle = 0.0f;   // s after the berths were laid: still settling in, moves happen at once
    float m_frozenIn = 0.0f;       // s the player's boat has been held fast by the ice
    std::vector<std::pair<uint32_t, uint32_t>> m_carryPairs; // boat and trailer (and tow car) bodies that don't touch
    int m_toldYard = 0;            // Teo's boats hauled out since he was last told
    water::Boat* berthBoat(Berth& b, std::vector<water::Boat*>& list);
    void layBerth(int model, const glm::vec3& at, float yaw, int group, std::vector<water::Boat*>& list);
    void findBoatYards();
    int storeBoat(int model, int berth, int yard, int spot);
    void dropStored(int index);      // its trailer and boat out of the world (the entry stays)
    void releaseStored(int index);   // the entry gone too (back in the water, or away)
    void stepCarriedBoats();
    void haulOwnedBoat(water::Boat& b, const char* why);
    struct BoatTraffic {
        water::Boat* boat = nullptr;
        glm::vec2 target{0.0f};
        float cruise = 0.5f;  // throttle it holds
        float stuck = 0.0f;   // seconds making no way
    };
    std::vector<BoatTraffic> m_boatTraffic;
    uint64_t m_boatTrafficSeed = 1;
    float m_boatTrafficTimer = 0.0f;
    int m_boatTrafficLog = 0;
    void stepBoatTraffic(glm::vec3 me);
    bool deepWater(glm::vec2 p, float depth) const;
    bool clearRun(glm::vec2 a, glm::vec2 b, float depth) const;
    std::string m_boatPrompt;
    std::unique_ptr<aircraft::AircraftSystem> m_aircraft;
    uint32_t m_pilotAircraft = 0, m_seatAircraft = 0, m_cabinAircraft = 0;
    glm::vec3 m_cabinStand{0.0f}; // where he stopped in the cabin (its frame): held there, not slid off a banked floor
    bool m_cabinStandHeld = false;
    uint32_t m_aboardLast = 0; // the aircraft he was last aboard, and when
    float m_aboardLastAt = -1e9f;
    glm::mat4 m_cabinCarry{1.0f};
    float m_cabinCarryTurn = 0.0f;
    bool m_cabinCarried = false;
    std::string m_seatName, m_aircraftPrompt;
    void stepAircraftBefore(const SimInput& input);
    void stepAircraftAfter();
    bool aircraftGetInOrOut(); // true: F was for an aircraft
    std::unique_ptr<WalkIn> m_walkIn;
    uint32_t m_walkCar = 0; // seated or lying in this walk-in vehicle (m_walkSpot)
    float m_walkSlideWait = 0.0f;
    uint32_t m_stairCar = 0;   // climbing (or coming down) this vehicle's stairs (WalkInPlan::stairs)
    float m_stairS = 0.0f, m_stairDir = 0.0f, m_stairPhase = 0.0f; // how far along them, which way, the stride
    int m_walkSpot = -1;
    std::string m_walkPrompt;
    void stepWalkInBefore(const SimInput& input);
    void stepWalkInAfter();
    bool walkInGetInOrOut(); // true: F was for walking about inside a vehicle (vehicles/WalkInSim.cpp)
    void walkInDriver();     // Y: a driver takes the wheel (Teo gets up into the back), or pulls over / drives on
    bool walkInStand(const Car& car, const glm::vec3& local, float faceYaw, const glm::vec3* from = nullptr);
    Car* hitchedCaravanAt(const glm::vec3& feet); // a still, hitched caravan with him by its coupler (F unhitches it)
    void standUpInAircraft();
    std::unique_ptr<bikes::BikeSystem> m_bikes;
    bikes::Bike* m_playerBike = nullptr;
    std::vector<BikeDock> m_bikeDocks;
    float m_bikeDockTimer = 0.0f, m_bikeRealTimer = 0.0f;
    std::string m_bikePrompt;
    bool getOffBike();
    bool footDownOff(const bikes::Bike& bike, const glm::quat& rot); // (BikeSim.cpp)
    void dropPlayerBike(); // off the bike at once (teleports, resets): it's left where it is
    void stepBikeDocks(const glm::vec3& me);
    void stepBikesBefore(const SimInput& input);
    void stepBikesAfter();
    void stepBikeRider(bool snap);
    void stepMotoRider(Player::BikeRide& ride, bool snap);
    // The player in their car's seat, or astride a quad or trike (CarModelData::Astride): hands on its bars.
    void seatPlayerIn(const Car& car);
    void stepScooterRider(Player::BikeRide& ride, bool snap);
    float m_bikeStanding = 0.0f;
    float m_motoFootDown = 0.0f; // a motorbike rider's left foot: 0 on the peg .. 1 down on the road
    std::vector<uint64_t> m_bikeDockNoRoom; // blocks whose kerb has no clear stretch for a dock or corral
    std::vector<NumberedBikeEvent> m_bikeEvents; // the last 64
    uint64_t m_bikeEventCount = 0;
    // The excavator ride, and the machines' collision (tracks + house, kinematic: they push cars and stop people).
    ExcavatorRide m_ride;
    CarBoarding m_board;
    void startBoarding(Car& car, int door);
    static constexpr float kBrakeToLeave = 14.0f; // m/s: F under this (about 50 km/h) brakes to a stop to get out; over it, a jump
    redline::physics::DriverInput boardingInput(const redline::physics::DriverInput& wanted) const; // what the car gets meanwhile
    void startLeaving(int door);
    bool stepBoarding(Car& car); // true: it placed him this step (not in the seat yet, or not any more)
    void finishLeaving(Car& car);
    void stepWalkToCar(SimInput& input); // walks him up to the door, then gets in
    std::string m_excavatorPrompt;
    std::string m_machinePrompt;
    uint32_t m_machineHintCar = 0;
    float m_machineHintUntil = 0.0f;
    struct ExcavatorBodies {
        JPH::BodyID tracks, house;
        bool seen = false;
    };
    std::unordered_map<uint32_t, ExcavatorBodies> m_excavatorBodies;
    void startExcavatorRide(uint32_t id);
    void stepExcavatorRide(const SimInput& input);
    void endExcavatorRide(); // out at once (a reset, a teleport): no climbing
    void stepExcavatorBodies();
    glm::vec2 m_waterWind{0.0f}; // the weather's wind over the water near the focus (boats' windage)
    void placeMarina();
    // Working boats tied up at the coast's piers (island towns' harbours, the fishing pier).
    void placeHarbours();
    bool getOffBoat();
    glm::vec3 m_waterFocus{0.0f};
    bool m_waterFocusSet = false;
    float m_hourOfDay = 12.0f;
    float m_fightHealHour = -1.0f; // the hour fight bodies (cuts, swelling, ribs) last healed to
    std::unique_ptr<construction::ConstructionSystem> m_construction;
    std::vector<construction::ConstructionEvent> m_constructionEvents;
    std::vector<std::pair<uint64_t, float>> m_ruinQuiet; // ruins seen quiet: since when (sim seconds)
    float m_constructionScan = 0.0f;
    bool m_constructionQuiet = false; // dev jumps: no messages
    void stepConstruction();
    void clearConstruction();
    void rebuildChunksAround(glm::vec2 lo, glm::vec2 hi);
    std::vector<nuclear::ReactorEvent> m_reactorEvents;
    float m_dose = 0.0f, m_doseRate = 0.0f;
    std::optional<glm::vec2> m_reactorScene;
    float m_reactorRig = 0.0f; // reactor seconds the fire crews have worked at getting water into Unit 0
    static constexpr float kReactorRigSeconds = 2.75f * 3600.0f; // the street the fire engines pump Unit 0 from
    int m_doseStage = 0;        // the dose milestones the player was told about
    float m_evacuateTimer = 0.0f;
    uint32_t m_reactorFireId = 0x9F000001u;
    void stepReactor(const SimInput& input);
    // Building fires handed to the fire department (their short ids -> lot seeds).
    std::vector<std::pair<uint32_t, uint64_t>> m_structureFireIds;
    std::vector<uint32_t> m_carFiresSpread; // burning cars that already set a building alight
    void shareStructureFires();
    std::unique_ptr<stealth::Stealth> m_stealth;
    float m_daylight = 1.0f;
    double m_powerShotsUpTo = -1.0;
    double m_buildingShotsUpTo = -1.0; // gunfire already handed to the buildings (stepBuildingShots)
    void stepBuildingShots();
    double m_boatShotsUpTo = -1.0;
    bool m_toldLeak = false, m_toldEngine = false;
    uint32_t m_prowlIncident = 0;
    float m_prowlTime = -100.0f;
    bool m_stealthAct = false; // F went to stealth this step
    std::vector<std::pair<glm::vec3, float>> m_powerSparks;

    std::shared_ptr<const World> m_world;
    redline::physics::HumanoidRig m_rig;
    std::unique_ptr<redline::physics::PhysicsWorld> m_physics;
    std::unique_ptr<redline::physics::CollisionStreamer> m_collision;
    JPH::BodyID m_safetyFloor;
    std::unique_ptr<Player> m_player;
    std::vector<CarModelData> m_carModels;
    std::unique_ptr<CarSystem> m_cars;
    std::unique_ptr<CarFences> m_carFences; // walkers stop at the drawn bodywork (vehicles/CarFences.h)
    std::unique_ptr<TrafficSystem> m_traffic;
    std::unique_ptr<PedestrianSystem> m_peds;
    Occupants m_occupants;
    std::unique_ptr<life::LifeSystem> m_life;
    std::unique_ptr<memory::MemoryStore> m_memory;
    std::unique_ptr<memory::Reputation> m_reputation;
    std::unique_ptr<investigation::Cases> m_cases;
    std::unique_ptr<memory::RevengeDirector> m_revenge;
    std::unique_ptr<memory::Memorials> m_memorials;
    std::unique_ptr<memory::FeudBook> m_feuds;
    FeudScene m_feudScene;
    int m_feudClashes = 0;
    float m_feudLook = 0.0f;
    void stepFeuds(double now, const glm::vec3& feet);
    bool startFeudScene(Pedestrian& a, Pedestrian& b, int kind);
    std::vector<uint32_t> m_avengerPeds, m_mourners;
    uint32_t m_vigilFor = 0;      // the memorial's victim whose vigil is on (0 none)
    float m_revengeTick = 0.0f, m_revengeLook = 0.0f;
    int m_revengeTries = 0;
    void stepRevenge();
    int startVigil(memory::Memorial& m);
    void stepLives(double now, const glm::vec3& feet);
    int startFuneral(const life::LifeChanges::Funeral& f);
    std::vector<uint32_t> m_funeralGoers;
    uint32_t m_funeralFor = 0;
    bool m_funeralForced = false;
    float m_livesTick = 0.0f;
    bool m_vigilForced = false; // (staged: stays till the dev/test moves on)
    bool spawnAvenger(bool force);
    std::vector<Disturbance> m_disturbances; // seen next step
    std::vector<TrafficObstacle> m_scratchObstacles, m_scratchCars;
    std::vector<PeriodMover> m_scratchMovers; // old Shy Town's traffic near Teo, as obstacles for the people
    std::vector<PoliceCall> m_newCalls, m_policeLog;
    std::unique_ptr<EmergencyServices> m_services;
    std::unordered_map<uint32_t, SuspectDescription> m_incidentDescriptions; // what witnesses saw, per incident
    // Teo: the character pack built in Blender (assets/characters/teo), or
    // the runtime body if it is missing.
    CharacterLook m_playerLook = [] {
        CharacterLook l;
        l.pack = "teo";
        l.outfit = {"jeans", "tee", "bomber", "trainers"};
        return l;
    }();
    std::string m_carrying;
    std::string m_gearMask, m_gearCarrying, m_gearTool;
    std::vector<Disturbance> m_serviceDisturbances;
    std::vector<std::string> m_messages;
    std::vector<aircraft::AircraftSystem::Arrival> m_aircraftArrivals;
    std::vector<RadioLine> m_radio;
    std::vector<glm::vec3> m_serviceShots;
    std::vector<Explosion> m_explosions;
    int m_officersHit = 0; // officers the player shot or hit (since the last step)
    law::DrivingWatch m_drivingWatch;
    std::vector<law::Happened> m_offences; // traffic offences waiting for the services' next step
    float m_lastRam = -100.0f, m_lastCarHit = -100.0f;
    int m_ticketsDue = 0, m_bailDue = 0;
    float m_health = 100.0f;
    std::vector<hud::Attack> m_attacks;
    float m_lastHurt = -100.0f;
    float m_wastedTimer = 0.0f, m_bustedTimer = 0.0f;
    void potholeJolts();
    PotholeThump m_lastThump;
    std::array<bool, 4> m_wheelInHole{};
    uint32_t m_potholeCar = 0;
    int m_potholeHits = 0;
    uint32_t m_arrestCarId = 0; // the car Teo was busted in or beside
    static constexpr float kWakeFade = 1.5f;
    bool m_waking = false, m_wakePressed = false;
    float m_wokeAt = -100.0f;
    bool m_blastFromCar = false; // blastAt is a car going up (its neighbours cook off)
    float m_time = 0.0f;
    float m_nextSchoolRemark = 30.0f; // (shutSchoolRemarks)
    uint32_t m_incident = 0;
    uint32_t m_weaponIncident = 0, m_shotIncident = 0;
    float m_lastShot = -100.0f;
    double m_heardUpTo = -1.0; // gunshots already passed on to the pedestrians
    bool m_weaponShown = false;
    Car* m_playerCar = nullptr;
    std::unique_ptr<combat::Combat> m_combat;
    std::unique_ptr<combat::ShotTargets> m_pedTargets; // the pedestrians, for m_combat
    std::unique_ptr<combat::ShotTargets> m_animalTargets; // the animals and birds
    std::unique_ptr<combat::ShotTargets> m_allTargets;    // both: what m_combat shoots at
    std::unique_ptr<wildlife::WildlifeSystem> m_wildlife;
    std::unique_ptr<hunting::Hunting> m_hunting;
    std::unique_ptr<body::Body> m_body;
    double m_bodyShotsUpTo = -1.0; // gunshots already counted toward stress
    int m_bodyStreak = 0;          // fight hit streak already counted toward strength training
    void stepWildlife(const SimInput& input);
    glm::vec3 m_playerCarVelocity{0.0f}; // last step's, to feel sudden stops
    // What the player has been told about their car's crash damage (so each warning comes once).
    uint32_t m_damageNotesCar = 0;
    uint32_t m_damageNotes = 0;
    float m_cabinFelt = 0.0f;           // cabin intrusion already turned into injuries (m)
    std::array<Moving, redline::physics::BoneCount> m_playerBones{};
    std::vector<Prop> m_props;
    SimInput m_pending;      // button presses waiting for the next step
    bool m_ducking = false;
    float m_driveLook = 0.0f; // the player's head at the wheel, eased into the turn (radians, + = left)
    std::vector<vehicles::ControlEvent> m_vehicleEvents; // the player's car (and the car left running)
    void postShocks();       // sirens, car fires and what the player is up to, as shocking events
    float groundUnder(glm::vec2 p) const;
    float m_accumulator = 0.0f;
    uint64_t m_stepsDropped = 0;
    float m_lastStepMs = 0.0f;
    uint32_t m_propCounter = 0;
};

} // namespace sandbox
