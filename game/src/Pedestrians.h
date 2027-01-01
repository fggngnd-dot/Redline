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
#include "motion/ActiveRagdoll.h"
#include "motion/Activities.h"
#include "motion/GetUp.h"
#include "ScenarioPoints.h"
#include "ShockingEvents.h"
#include "Streets.h"
#include "Traffic.h"
#include "World.h"
#include "damage/BloodEvents.h"
#include "damage/Wounds.h"
#include "dice/DicePose.h"
#include "fight/FightPose.h"

#include <redline/anim/PoseBlend.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <array>
#include <functional>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {

namespace life {
class LifeSystem;
}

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
    uint8_t hops = 0;       // panic passed on from runner to runner: how many times (it dies out after 2)
    uint32_t onlyFor = 0;   // non-zero: only this person noticed it (stealth/: their detection meter filled)
    uint8_t stars = 0;      // wanted stars an officer who sees it gives (0: by kind)
};

// A call to the police: what a witness reported, where and when.
struct PoliceCall {
    uint32_t incident = 0;
    float time = 0.0f;        // game seconds
    glm::vec3 position{0.0f}; // where it happened
    std::string what;
    int callers = 1;
    bool crime = true;  // false: an accident (an ambulance, not a manhunt)
    Disturbance::Kind kind = Disturbance::Kind::Panic;
    float distance = 20.0f;   // the closest caller's distance from it (close: a better description)
    bool saw = true;          // somebody saw it (not just heard shots)
};

// The first kCivilianLooks of pedLooks() are everyday people; after them
// come the uniforms of the emergency services (see ResponderLook).
constexpr int kCivilianLooks = 40;
enum class ResponderLook {
    OfficerMale, OfficerFemale, OfficerMale2, ParamedicMale, ParamedicFemale, Firefighter, Firefighter2,
    // The city's crews (city/CityServices.h): hi-vis over work clothes.
    SanitationMale, SanitationFemale, SanitationMale2, // Streets & Sanitation: lime hi-vis jackets, navy work pants
    TowDriver,       // Calder Road Towing: dark work shirt, hi-vis
    ParkingAide,     // the Dept. of Fine-ance's ticket writers: light blue shirt, navy, hi-vis
    RoadCrew, RoadCrewFemale, // Dept. of Transportation: orange hi-vis
    Lineworker,      // Lakeshore Electric: yellow hi-vis, denim
    AnimalControl,   // Animal Care & Control: khaki
    PestControl,     // Bureau of Rodent Control: dark green
    Builder, Builder2, BuilderFemale, // building trades: hi-vis vests over work shirts, jeans, boots
    Coroner, CoronerFemale, // the medical examiner's removal crew: navy jackets, khaki trousers
    MailCarrier, MailCarrierFemale, // the U.S. Mail: pale blue shirts, navy-grey trousers
    Landscaper, Landscaper2, // a lawn crew: lime hi-vis tees, work trousers or jeans, boots
    Soldier, Soldier2, SoldierFemale, // the Kaskaw National Guard (six stars): camouflage fatigues, tan boots
    // Street vendors (city/StreetVendors.cpp): their own everyday clothes, an apron, a badge.
    Paletero, Paletero2, Elotera, TamaleMan, HotDogVendor, StreetWiserVendor, StreetWiserVendor2, IceCreamDriver,
    // TV news crews (city/NewsCrews.cpp): reporters dressed for the camera, photographers for the work.
    Reporter, ReporterFemale, Photographer, PhotographerFemale,
    // Funeral clothes (living city L12, life/Changes.h): dark suits, black dresses and coats.
    MournerOldMan, MournerOldWoman, MournerMan, MournerWoman, MournerMan2, MournerOldWoman2, MournerMan3, MournerWoman2,
    Count
};
inline int responderLook(ResponderLook l) { return kCivilianLooks + int(l); }

// One kind of person: their body and clothes (the look is drawn by the game;
// the simulation only needs their height for the skeleton).
struct PedLook {
    CharacterLook look;
    int rig = 0; // index into PedestrianSystem::rigs()
    float walkSpeed = 1.35f;
    bool female = false;
    bool older = false;
    // A sculpted person's garments by name ("crew", "coat", "skirt"...; empty for the others, whose look says it all).
    std::string top, over, legs;
    char style = 0; // theirs from crowd.txt (c casual, o office, s sporty), which wins over what the look suggests
    // A sculpted person's look before their sculpt took it over (rig < 0: none): in the past (time travel) they dress
    // in the period's clothes, which only the older bodies can wear, until the sculpts have period outfits of their own.
    CharacterLook before;
    int beforeRig = -1;
};
// The people of Kaskaw: a fixed set of looks, the same every run.
const std::vector<PedLook>& pedLooks();
// Testing (REDLINE_STREET_ONLY=1): swaps an everyday look for one of the sculpted people's. Otherwise returns it as it is.
int streetOnly(int look, uint64_t seed);

// Winter S6: how warmly Kaskaw dresses. People go by the wind chill (the "feels
// like" temperature): 0 warm (shorts weather) .. 4 bitter (long coats, hats,
// scarves, gloves and boots on nearly everyone).
enum class DressTier { Hot, Warm, Mild, Cool, Cold, Bitter }; // Hot: summer S10 (heat index >= 29 C)
// The NWS / Environment Canada wind chill (C) for air at `tempC` and a 10 m wind of `windMs`.
float windChill(float tempC, float windMs);
DressTier dressTierFor(float feelsLikeC);
// Dresses a look for the tier (deterministic by `seed`: the same person picks
// the same coat and hat every time). Uniforms keep their colours and add the
// winter issue (a closed coat, gloves, a knit cap) when it's cold.
void dressForWeather(PedLook& look, DressTier tier, uint64_t seed, bool uniform);
// pedLooks(), each dressed for the tier.
std::vector<PedLook> dressedLooks(DressTier tier);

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
        Responding,    // police, paramedics, firefighters: doing what their orders say (services/)
        Carried,       // a patient on a stretcher: placed by the paramedics carrying them
        Investigating, // something caught their eye (stealth/): stop and stare, or walk over for a look (orders.goal)
        Fighting,      // in a fist fight (fight/FightSystem.h): moves where orders.goal says, faces orders.face, poses from `stance`
        Watching,      // watching a fight: edges to a spot in the ring (orders.goal), films it or cheers
        Seated,        // sitting in a car (seatedIn): placed in the seat by vehicles/Occupants, takes no part in the street
    };
    // Who they are. Everyone but civilians works for the emergency services
    // and is told what to do by them (services/Services.h): they don't run
    // from guns or call the police.
    enum class Role : uint8_t { Civilian, Officer, Paramedic, Firefighter };
    // What a responder's hands are doing.
    enum class Action : uint8_t {
        None,
        AimPistol,  // pistol up at the target (orders.face)
        PistolLow,  // drawn, pointing at the ground
        Kneel,      // kneeling by a patient, hands working
        Hose,       // both hands on a fire hose, aimed at orders.face
        Carry,      // holding a stretcher's handles in front
        Talk,       // standing, talking with someone (a hand gesturing)
        Notepad,    // writing in a notebook
        Cuff,       // reaching forward to cuff someone
        Radio,      // talking into the shoulder radio
        Drag,       // bent over, dragging someone backwards by the collar
        Dice,       // round a dice game: crouched, betting, shooting (`dice`)
        Work,       // doing `activity` (motion capture: sweeping, hammering, directing traffic...), its prop in hand
    };
    struct Orders {
        glm::vec2 goal{0.0f};   // where to go (if hasGoal)
        float speed = 1.4f;     // how fast (m/s): 1.4 walk, 3 jog, 5.5+ run
        bool hasGoal = false;
        float arriveWithin = 0.4f;
        glm::vec3 face{0.0f};   // what to look at (if hasFace)
        bool hasFace = false;
        Action action = Action::None;
        float lastShot = -100.0f; // game time of their last shot (for the muzzle flash)
    };

    uint32_t id = 0;
    int look = 0;
    uint64_t seed = 0;
    State state = State::Walking;
    float stateTime = 0.0f;

    glm::vec3 position{0.0f};  // feet
    float yaw = 0.0f;          // facing (0 = +Z)
    glm::vec2 velocity{0.0f};
    glm::vec2 avoid{0.0f};       // a sidestep round a lamp post, bin, tree or wall corner seen just ahead
    float avoidFor = 0.0f;       // seconds the sidestep holds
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
    float witnessedFrom = 20.0f;  // how far away they were (how much they could make out)
    bool witnessedSaw = true;     // saw it (false: only heard it)
    Disturbance::Kind witnessedKind = Disturbance::Kind::Panic;
    bool witnessedCrime = false;
    bool willCall = false;
    bool called = false;
    float calmIn = 0.0f;
    uint8_t panicHops = 0;   // scared second hand: how far from the real thing (Disturbance::hops)
    float sinceScare = 0.0f; // seconds since the last thing that scared them (they calm down ~15 s after)

    // Knocked down.
    // Staff at a counter (places/PlaceSystem): they keep to their post, never
    // wander off or run away (they duck behind the counter instead) and are
    // only removed by removeStaff().
    bool stationed = false;
    bool hurtByPlayer = false; // the player shot, hit or took them down: a body someone finding it reports
    glm::vec3 post{0.0f};
    float postYaw = 0.0f;

    std::unique_ptr<redline::physics::HumanoidRagdoll> ragdoll;
    std::unique_ptr<motion::ActiveRagdoll> active; // its muscles: staggering, bracing, lying hurt
    State beforeStagger = State::Walking;          // what they were doing when shoved
    motion::GetUp getUp;                           // getting up with motion capture
    bool mocapGetUp = false;
    float recoverBlend = 1.0f;                     // easing from the ragdoll back into animation
    glm::vec3 posedAt{0.0f};                       // where they stood when their pose was last worked out (animation LOD)
    bool posed = false;
    float injury = 0.0f;            // 0 fine .. 1 badly hurt (stays down)
    float stillTime = 0.0f;
    redline::physics::HumanoidPose getUpFrom;
    glm::vec3 getUpPelvisFrom{0.0f};

    // The emergency services.
    Role role = Role::Civilian;
    Orders orders;
    uint32_t unit = 0;    // the unit (car and crew) they belong to
    bool keep = false;    // not tidied away when far from the player (on a job, or a patient)
    bool riding = false;  // riding on a vehicle (a garbage truck's back step): not an obstacle for traffic
    float raised = 0.0f;  // standing on something above the ground (a line truck's bucket), metres
    bool hidden = false;  // inside a vehicle: not drawn, not in anyone's way
    // Sitting in a car (vehicles/Occupants.h): still hidden from the street's goings-on (not in
    // anyone's way, reacts to nothing), but drawn in seat `seat` of car `seatedIn` (0 = not seated).
    uint32_t seatedIn = 0;
    uint8_t seat = 0;
    bool atGoal() const { return !orders.hasGoal || glm::length(glm::vec2(position.x - orders.goal.x, position.z - orders.goal.y)) <= orders.arriveWithin + 0.05f; }

    // Fighting (fight/FightSystem.h). inFight: once they've caught their balance
    // or got up, they go back to the fight (not running off). held: in someone's
    // clinch, placed by the fight system. carried: what's in their hand
    // (combat::WeaponId: 0 = nothing). disarmed: an officer whose pistol was taken.
    bool inFight = false;
    bool held = false;
    uint8_t carried = 0;
    int carriedRounds = 0;
    bool disarmed = false;
    fight::Stance stance;
    dice::DiceStance dice; // round a dice game (dice/DiceSystem.h)

    // Wounds (damage/Wounds.h): where they're hurt, bleeding, alive or dead.
    damage::BodyDamage wounds;
    // Fire (PedestrianSystem::heat, from Simulation's fire heat): the radiant heat on them, what it has done
    // to them, and their clothes alight.
    float heatQ = 0.0f;           // kW/m² on them now
    glm::vec3 heatFrom{0.0f};     // which way it comes from (unit, level; 0: all round)
    float heatDose = 0.0f;        // thermal dose taken, (kW/m²)^4/3 s: ~100 reddens, ~300 blisters, ~1500+ kills
    float igniting = 0.0f;        // 0..1 their clothes heating toward catching
    float burning = 0.0f;         // seconds on fire (0: not alight)
    float burnLeft = 0.0f;        // seconds until the flames on them go out
    float smoulder = 0.0f;        // seconds of thin smoke still coming off them after the flames went out
    float smoulderFor = 0.0f;     // how long that smoke was set to last (it thins out over it)
    float charred = 0.0f;         // 0..1 how much of them is blackened (CrowdMeshes draws it, from a photo char map)
    glm::vec3 charFrom{0.0f};     // the side that took it (body frame: +z their front, +x their left; 0: all round)
    float shield = 0.0f;          // 0..1 an arm up over the face against the heat (eased, in pose)
    float flail = 0.0f;           // 0..1 arms beating at the flames (eased, in pose)
    float heatAge = 9.0f;         // seconds since heat() last told them (stale: no heat on them)
    float stagger = 0.0f;          // seconds left of being knocked back by a hit
    glm::vec2 staggerPush{0.0f};   // how fast (m/s) at the start
    float staggerSide = 0.0f, staggerBack = 0.0f; // the hit came from the left (+) / front (+)
    bool crawling = false;         // dragging themselves along the ground (Down)
    float crawlTime = 0.0f;        // seconds spent crawling
    float crawlYaw = 0.0f;
    float crawlBlend = 0.0f;       // 0..1 from the pose they lay in to the crawl
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> crawlFrom{};

    // Everyday life (Ambient.cpp): what they're doing besides getting somewhere.
    // Standing or sitting at something (state Idle, for activityFor seconds),
    // or something in their hands as they walk (a phone, a coffee, a smoke).
    motion::Activity activity = motion::Activity::None;
    float activityTime = 0.0f;   // seconds into it
    float activityFor = 0.0f;    // Idle: seconds until they finish and move on (0: a short pause)
    float activityBlend = 0.0f;  // how far it's faded in (walking: the arms; standing: from the walk)
    motion::Prop carry = motion::Prop::None; // carried as they walk: a shopping bag, a box, a suitcase
    redline::anim::HandGrips hands; // what each hand is closed round (motion/Hands.h), easing between grips
    // Switching what drives the pose (a new state or order): the old pose
    // fades out of the new one instead of snapping (anim::PoseInertializer; drawn only, via `shown`).
    redline::anim::PoseInertializer inertia;
    int poseSource = -1;
    // What's drawn, when it differs from `bones` (feet planted on a kerb by
    // foot IK: looks only, the simulation keeps using `bones`).
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> shown{}, previousShown{};
    bool hasShown = false, hadShown = false;
    // Foot locks (drawn only): a foot that has come down stays where it landed until the stride lifts it,
    // instead of sliding along with the clip (lockFeet).
    struct FootLock {
        glm::vec3 at{0.0f};
        glm::vec3 was{0.0f}; // where the clip had the ankle last step (how fast it moves: the standing foot barely does)
        float weight = 0.0f;
        float out = 1.0f; // seconds since it let go (it eases off over kRelease)
        float yaw = 0.0f; // which way they faced when it came down (turning on the spot lets it go)
        bool on = false, seen = false;
    };
    std::array<FootLock, 2> footLock{};
    // Foot IK's lift for each foot onto a kerb or a slope (m), eased: read straight, a foot crossing the kerb's
    // edge jumped 15 cm in one step and the knee snapped with it.
    float kerbLift[2] = {0.0f, 0.0f};
    const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& drawBones() const { return hasShown ? shown : bones; }
    const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& drawPreviousBones() const
    {
        return hasShown && hadShown ? previousShown : previousBones;
    }
    motion::Gait style = motion::Gait::Normal; // their walk when nothing's wrong (cool, relaxed, sad...)
    bool jogger = false;
    uint32_t scene = 0;          // a scene they're part of (a group chatting, a busker's crowd...)
    uint32_t follow = 0;         // walking along beside this person (friends, a couple)
    float followSide = 0.75f;    // metres to the side of them (+ = their right)
    float seatHeight = -1.0f;    // sitting: the seat's top above their feet (< 0: not sitting)
    float footrest = -1.0f;      // sitting on a stool: its footring's height (< 0: PedestrianSystem::footrestHeight)
    float sitBlend = 0.0f;       // 0 standing .. 1 down on the seat
    float rising = 0.0f;         // seconds left of getting up from a seat
    glm::vec2 faceTo{0.0f};      // Idle in a scene: the point they face
    bool facePoint = false;
    glm::vec3 lookPoint{0.0f};   // where their eyes are (a speaker, the player, a commotion)
    float lookWeight = 0.0f;     // 0..1, eased
    float lookWant = 0.0f;       // what lookWeight eases toward
    float lookTurn = 0.0f, lookTilt = 0.0f; // the head's turn and tilt as drawn: swung toward lookPoint, never jumped
    float lookFade = 1.0f;       // eased share kept when the thing is round behind them
    bool lookTurning = false;    // (lookTurn/lookTilt hold a value)
    // A dog on a lead (drawn by AmbientView from these).
    bool dog = false;
    int dogBuild = 0;
    glm::vec3 dogPos{0.0f};
    float dogYaw = 0.0f, dogPhase = 0.0f, dogSpeed = 0.0f, dogSniff = 0.0f;
    uint32_t dogHandler = 0; // an animal control officer leading it on a catch pole (city/), 0 = none
    // At a scenario point (ScenarioPoints.h): walking over to it, then using it.
    uint32_t pointKey = 0;      // the point (0: none)
    bool toPoint = false;       // still on the way over
    glm::vec2 pointAt{0.0f};
    float pointYaw = 0.0f;
    float pointSeat = -1.0f;
    float pointStay = 0.0f;
    motion::Activity pointAct = motion::Activity::None;
    float nextPointLook = 0.0f; // game time of their next look round for one
    // Shocking events (ShockingEvents.h): the last one they reacted to, and how.
    uint32_t shockId = 0;
    std::array<uint32_t, 4> shocksSeen{}; // the last few events they reacted to (each only once)
    uint8_t shockPriority = 0;
    float shockUntil = 0.0f;    // game time the reaction is over (a smaller event can take over again)
    ShockReaction shockReaction = ShockReaction::Ignore;
    float outColdUntil = 0.0f;  // game time they come round after fainting
    float pointing = 0.0f;      // 0..1: their arm's out at what they're looking at
    bool onBoothPhone = false;  // the call they're making is on a public phone
    // Before anyone carried a phone: a witness with a booth to run to, or the time their call goes in
    // from the nearest house or shop (0: none).
    bool toBooth = false;
    glm::vec2 boothAt{0.0f};
    float callAt = 0.0f;
    float lastBark = -100.0f;   // game time they last said something
    // The living city (life/Life.h): who they are and where they're going.
    uint32_t resident = 0;       // life::ResidentId (0: a stranger the census doesn't know)
    bool passerBy = false;       // from elsewhere on the island, passing through
    bool umbrella = false;       // has one up (it's raining)
    // Their memory of Teo (memory/Memory.h, kept by the Simulation): applied when they appear.
    bool memoryApplied = false;
    bool acknowledged = false;   // nodded, waved or glared at him this time
    bool hurtNoted = false;
    bool deathNoted = false;     // their family's been told (memory/Social.h)
    bool confronted = false;     // came at him over a grudge this time
    uint32_t crimeNoted = 0;     // the incident they saw that's been remembered
    float moodSynced = 0.0f;     // playerMood as last written to their memory
    bool hasDest = false;        // walking somewhere: their door, the El stop, a bar
    glm::vec2 dest{0.0f};        // the door they're heading for (they go in when they reach it)
    int destBx = 0, destBz = 0;
    uint8_t doing = 0;           // life::Doing
    bool goingIn = false;        // stepping in through the door (removed once there)
    bool wentIn = false;         // gone inside: tidied away next step
    // How they feel about the player: + greeted kindly, - insulted (greet/antagonize).
    float playerMood = 0.0f;
    uint8_t insults = 0;
    float lastInsult = -100.0f;

    // Every bone, this step and last (for smooth drawing).
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> bones{}, previousBones{}, blendFrom{};
};

struct PedestrianStats {
    int total = 0, walking = 0, crossing = 0, waiting = 0, fleeing = 0, cowering = 0, calling = 0, down = 0, ragdolls = 0;
    int seated = 0; // sitting in the traffic (vehicles/Occupants.h), not in `total`
};

class PedestrianSystem {
public:
    explicit PedestrianSystem(redline::physics::PhysicsWorld& physics);
    ~PedestrianSystem();

    void clear();
    // Animation LOD: people far from the camera have their pose worked out
    bool avoidScenery = true; // step round posts, bins, trees and walls seen ahead
    // less often (every 2nd step beyond animationLodNear metres, every 4th
    // beyond animationLodFar), sliding along with their feet in between.
    bool animationLod = true;
    float animationLodNear = 55.0f, animationLodFar = 110.0f;
    bool footIK = true; // feet planted on kerbs and slopes (within animationLodNear): drawn only (Pedestrian::shown)
    // Where the camera is (set every frame); the player's position if never set.
    void setViewPoint(const glm::vec3& p) { m_viewPoint = p; m_hasViewPoint = true; }
    // One step. `centre`: the player (people live around them). `cars`: the
    // cars around, to be hit by. `disturbances`: what happened this step.
    void step(const World& world, const glm::vec3& centre, const std::vector<TrafficObstacle>& cars,
              const std::vector<Disturbance>& disturbances, float time, float dt);
    // After the physics step: knocked-down people follow their ragdolls.
    void afterPhysics();
    // Someone pulled out of their car (carjacking): they run.
    // A member of staff standing at `feet` facing `yaw` (see Pedestrian::stationed).
    // seat >= 0: sitting on a seat that high (a stool, a park bench).
    uint32_t spawnStaff(const glm::vec3& feet, float yaw, int look, float seat = -1.0f);
    // A resident of the census (life/) in person at `at`: one of the people who come after Teo
    // or stand at a vigil (memory/Revenge.h). stay: they hold that spot (a vigil) until removed.
    Pedestrian& spawnResident(const World& world, uint32_t resident, int look, glm::vec2 at, float yaw, bool stay);
    void removeStaff(uint32_t id);
    // Someone sitting in a car's seat (drawn there; vehicles/Occupants places them each step).
    Pedestrian* spawnSeated(int look, uint32_t car, int seat, const glm::vec3& hips, const glm::quat& rotation,
                            const redline::physics::HumanoidPose& pose);
    // Puts a seated person's body in the seat: hips at `hips`, facing the car's way, in `pose`.
    void seat(Pedestrian& p, const glm::vec3& hips, const glm::quat& rotation, const redline::physics::HumanoidPose& pose);
    void spawnFleeing(const World& world, const glm::vec3& feet, const glm::vec3& from, int look, uint32_t incident,
                      const std::string& what);

    const std::vector<std::unique_ptr<Pedestrian>>& people() const { return m_people; }
    std::vector<std::unique_ptr<Pedestrian>>& people() { return m_people; }
    // A police officer, paramedic or firefighter, standing at `feet`.
    Pedestrian* spawnResponder(const World& world, Pedestrian::Role role, int look, const glm::vec3& feet, float yaw,
                               uint32_t unit);
    void remove(uint32_t id);
    // Knocks someone down hurt (tests, and later the weapons): `severity` 0..1.
    void injure(Pedestrian& p, const glm::vec3& push, float severity) { knockDown(p, push, severity); }
    // Standing pose for someone placed by hand (a patient on a stretcher): lying on their back.
    void poseLying(Pedestrian& p, const glm::vec3& pelvis, float yaw);
    float groundHeight(const World& world, glm::vec2 p) const { return groundY(world, p); }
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
    // How much fuller than the population table the sidewalks are (old Shy Town: a city that walked).
    float crowdBoost = 1.0f;
    // A walking city's crowd (old Shy Town): packed in round Teo rather than spread evenly over the blocks,
    // thickest at the corners, and topped up faster.
    bool packed = false;
    // The living city (life/Life.h): when set, the people who spawn are residents whose day puts
    // them right there right now, and how full the sidewalks are comes from their days too.
    life::LifeSystem* life = nullptr;
    float lifeBlend = 0.8f;      // how much the crowd size follows the residents (vs the population table)
    float rain = 0.0f;           // mm/h where the player is (umbrellas up, people hurrying)
    // How much likelier (>1) or less likely (<1) this witness is to call the police: what they
    // think of Teo and his standing round here (memory/Social.h). Unset: 1.
    std::function<float(const Pedestrian&)> callBias;
    bool snowing = false;
    // Winter look (set each step by the simulation): 0..1 how hunched people walk against the cold
    // and wind (chin tucked, shoulders up, hands in pockets), and which way the wind blows (unit x,z).
    float hunch = 0.0f;
    glm::vec2 windDir{0.0f};
    int wentInside() const { return m_wentInside; }
    int cameOut() const { return m_cameOut; }
    float range = 130.0f; // people further than this from the player are removed
    int maxBodies = 20;   // people lying hurt (Down) kept around the player; the furthest beyond this are cleared away
    int bodiesCleared() const { return m_bodiesCleared; }

    // Pushes people out of the way of someone walking through them (the player).
    void makeWay(const glm::vec3& who, float radius);
    // Someone (the player) moving at `velocity` runs into whoever's in the way:
    // slow, they sidestep (makeWay); fast, they're shoved and stagger or fall.
    void bump(const glm::vec3& who, const glm::vec3& velocity, float radius);
    // Sends someone running from `from` (a fight they lost their nerve in).
    void flee(const World& world, Pedestrian& p, const glm::vec3& from)
    {
        p.state = Pedestrian::State::Fleeing;
        p.stateTime = 0.0f;
        p.threat = from;
        p.fear = std::max(p.fear, 0.9f);
        p.calmIn = 6.0f;
        chooseNext(world, p, &p.threat);
    }
    // People bump() ran into since the last call (by id).
    std::vector<uint32_t> takeBumped() { std::vector<uint32_t> o; o.swap(m_bumped); return o; }
    // A physical hit someone may stagger from (a shove, a punch, a blast, a
    // bullet): their body becomes an active ragdoll that tries to keep its
    // feet (motion/ActiveRagdoll.h). Returns false if no ragdoll was free.
    bool stagger(Pedestrian& p, const motion::Hit& hit);

    // Fighting: the person with this id (null if gone), their skeleton, and a
    // hit. A bullet always puts someone down; a blow does when it's hard or
    // they're already hurt (else they run). `damage`: 100 is down for good.
    // Returns true if they won't get up.
    Pedestrian* find(uint32_t id);
    const Pedestrian* find(uint32_t id) const { return const_cast<PedestrianSystem*>(this)->find(id); }
    const redline::physics::HumanoidRig& rigOf(const Pedestrian& p) const;
    bool hurt(Pedestrian& p, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee);
    // A hit through the wound model (damage/Wounds.h): `energy` relative to a
    // 9 mm round. Gunshots stagger, drop or kill depending on where they land;
    // shotguns and big rifles can sever limbs and crush heads (gore setting).
    // True if it killed them (or they were already dead).
    bool wound(Pedestrian& p, int bone, damage::Cause cause, float energy, const glm::vec3& impulse, const glm::vec3& point,
               damage::Organ forceOrgan = damage::Organ::None, int forceReaction = -1);
    // Radiant heat on someone (Simulation::stepFireHeat, every `dt` seconds): `q` kW/m², coming from `from`
    // (unit; 0 when it comes from all round). They shield their face and back off from it, run from it when it
    // hurts, and their clothes catch from a long hot soak or in the flames (then they run, beat at them and go
    // down). Lying people only take the dose. (Fire/heat numbers: SFPE handbook; fire/FireHeat.h.)
    void heat(Pedestrian& p, float q, const glm::vec3& from, float dt);
    // Sets someone alight (a fireball, a burning spill under them): their clothes burn for `seconds`.
    void setAlight(Pedestrian& p, float seconds);
    // People alight now (for the flames drawn on them and their light).
    int burningCount() const;
    // An explosion: everyone within `radius` thrown, burnt, torn apart near the middle.
    void blast(const glm::vec3& centre, float radius, float strength);
    // Everyday life (Ambient.cpp). `hour` (0..24) changes what people get up
    // to: coffee and dog walks in the morning, lunch at noon, beers, smokes
    // and arguments at night. `ambient` off: people only walk (the old crowd).
    float hour = 12.5f;
    bool ambient = true;
    // The date in the time travel game, YYYYMMDD (0: today). Nobody phones, texts or films in the
    // street before there were phones to do it with, and it changes what they make of the time car.
    int today = 0;
    int year() const { return today / 10000; }
    // Something dropped when its owner ran or was knocked over (a coffee, a phone...).
    struct DroppedProp {
        motion::Prop prop = motion::Prop::None;
        glm::vec3 position{0.0f}, velocity{0.0f};
        float yaw = 0.0f, tilt = 0.0f, age = 0.0f;
        bool resting = false;
    };
    const std::vector<DroppedProp>& dropped() const { return m_dropped; }
    // What someone is holding, and the scene kinds (for tests and the HUD).
    static motion::Prop heldProp(const Pedestrian& p);
    // Seated, the legs placed by code: thighs over the seat, feet flat on the floor or on a stool's footring.
    void seatedLegs(const Pedestrian& p, redline::physics::HumanoidPose& pose) const;
    // Seats above this (metres) are stools: the feet go on a ring rather than the floor.
    static constexpr float kStoolSeat = 0.6f;
    // How high the feet rest under a seat that height: the floor, or a stool's footring.
    static float footrestHeight(float seat);
    static bool onFootCarry(const Pedestrian& p);
    struct AmbientStats {
        int scenes = 0, busy = 0, sitting = 0, withProps = 0, pairs = 0, dogs = 0, groups = 0, buskers = 0, workers = 0;
        int activities[int(motion::Activity::Count)] = {};
    };
    AmbientStats ambientStats() const;
    // Scenario points (ScenarioPoints.h): a block's points (worked out once,
    // then kept while the block is near), how many times someone walking by
    // stepped over to use one, and how many are at one now.
    const std::vector<ScenarioPoint>& blockPoints(const World& world, int bx, int bz);
    int pointVisits() const { return m_pointVisits; }
    int peopleAtPoints() const;
    // The population table's row for this place at the current hour (Population.h).
    PopRow populationAt(const World& world, glm::vec2 p) const;

    // Shocking events (ShockingEvents.h): post one and the people who notice
    // react in their own way. A post with the same kind and source (a car, a
    // person) refreshes the event already going; without a source, one of the
    // same kind within a few metres. Returns its id.
    uint32_t shock(Shock kind, const glm::vec3& at, uint32_t source = 0, bool byPlayer = false);
    const std::vector<ShockingEvent>& shocks() const { return m_shocks; }
    int shockReactions(ShockReaction r) const { return m_shockReactions[size_t(r)]; }
    int shockReactions(Shock kind, ShockReaction r) const { return m_reactionsTo[size_t(kind)][size_t(r)]; }
    // What people say out loud (remarks, replies): shown as subtitles near the player.
    struct Bark {
        uint32_t who = 0; // pedestrian id (0: the player)
        std::string line;
        float time = 0.0f;
    };
    // Someone says this out loud now (a subtitle when Teo is near), whatever else is being said.
    void remark(uint32_t id, const std::string& line)
    {
        if (Pedestrian* p = find(id))
            say(*p, line, true);
    }
    std::vector<Bark> takeBarks()
    {
        std::vector<Bark> b;
        b.swap(m_barks);
        return b;
    }
    // The player greets (or antagonizes) the person nearest in front of them.
    struct Exchange {
        enum class Outcome : uint8_t { Nobody, Friendly, Cold, Scared, Shrugged, InsultedBack, BackedOff, SquaresUp };
        uint32_t who = 0;
        std::string said, reply;
        Outcome outcome = Outcome::Nobody;
    };
    Exchange playerSpeaks(const World& world, const glm::vec3& feet, glm::vec2 facing, bool antagonize, bool armed);
    struct Scene; // a little scene of everyday life (AmbientScene.h)
    // Screenshot / test helper: starts a scene of `kind` (see Ambient.cpp:
    // 0 bench, 1 group, 2 loner, 3 worker, 4 argument, 5 busker, 6 play,
    // 7 grass, 8 window washer) on the block nearest `near`. Returns its id or 0.
    uint32_t spawnSceneAt(const World& world, int kind, const glm::vec3& near);

    // Blood that just flew (for the gore drawing), since the last call.
    std::vector<damage::BloodEvent> takeBloodEvents();
    void addBloodEvent(const damage::BloodEvent& e) { m_blood.push_back(e); }

private:
    bool plantFeet(const World& w, Pedestrian& p, const redline::physics::HumanoidRig& rig,
                   redline::physics::HumanoidPose& pose, float dt) const;
    // The planted foot held where it landed (Player::lockFeet's rule): true if the pose changed.
    bool lockFeet(const World& w, Pedestrian& p, const redline::physics::HumanoidRig& rig, redline::physics::HumanoidPose& pose,
                  float dt) const;
    const World* m_poseWorld = nullptr; // set while pose() runs inside step()
    glm::vec3 m_viewPoint{0.0f};
    bool m_hasViewPoint = false;
    uint32_t m_poseTick = 0;
    void spawnAround(const World& world, const glm::vec3& centre, bool initial);
    // The living city: residents stepping out of their own doors near the player (life/).
    void spawnDepartures(const World& world, const glm::vec3& centre);
public:
    // Someone who knows Teo reacts on seeing him: a wave and a hello (`warm`), or a hard look
    // and a muttered word. `line` is what they say ("" for nothing).
    void acknowledge(Pedestrian& p, const glm::vec3& player, bool warm, const std::string& line);
private:
    void chooseNext(const World& world, Pedestrian& p, const glm::vec3* awayFrom);
    void react(Pedestrian& p, const Disturbance& d, float dist);
    void knockDown(Pedestrian& p, const glm::vec3& velocity, float severity);
    bool makeRagdoll(Pedestrian& p, const glm::vec3& velocity);
    // Someone lying still (their ragdoll freed) made a body again when something comes onto them.
    void wakeStillBody(Pedestrian& p, const glm::vec3& push);
public:
    int stillBodiesWoken() const { return m_stillBodiesWoken; } // (for the checks: bodies made physical again when touched)
private:
    int m_stillBodiesWoken = 0;
    void hitByCar(Pedestrian& p, const glm::vec3& carVelocity, const glm::vec2& side, float carSpeed);
    void recover(Pedestrian& p);
    void pose(Pedestrian& p, float dt);
    // Everyday life (Ambient.cpp).
    bool dressWalker(const World& world, Pedestrian& p, uint64_t seed); // true: add a friend walking along
    void addCompanion(const World& world, Pedestrian& leader);
    void spawnScenes(const World& world, glm::vec2 centre, bool initial);
    uint32_t makeScene(const World& world, int kind, int bx, int bz, uint64_t seed, glm::vec2 centre);
    void stepAmbient(const World& world, float dt);
    void stepDog(const World& world, Pedestrian& p, float dt);
    void endActivity(Pedestrian& p, bool drop);
    void pickPause(Pedestrian& p);
    bool followLeader(Pedestrian& p, glm::vec2& want, float& faceYaw, bool& faceSet);
    void ambientPose(Pedestrian& p, redline::physics::HumanoidPose& pose, float dt);
    Pedestrian& addPerson(const World& world, glm::vec2 at, float yaw, int look, uint64_t seed);
    std::vector<std::unique_ptr<Scene>> m_scenes;
    std::unordered_map<uint64_t, std::vector<ScenarioPoint>> m_points;
    int m_pointVisits = 0;
    std::vector<ShockingEvent> m_shocks;
    uint32_t m_nextShock = 1;
    float m_nextShockScan = 0.0f;
    float m_lastBarkAny = -100.0f;
    std::vector<std::pair<std::string, float>> m_recentLines; // (say: the same words aren't heard twice in a minute and a half)
    std::array<int, size_t(ShockReaction::Count)> m_shockReactions{};
    std::array<std::array<int, size_t(ShockReaction::Count)>, size_t(Shock::Count)> m_reactionsTo{};
    std::vector<Bark> m_barks;
    void stepShocks(const World& world, float dt);
    void reactToShock(const World& world, Pedestrian& p, const ShockingEvent& e, float dist, bool again);
    void watchShocks();                 // eyes (and pointing arms) follow what they're looking at
    void faint(Pedestrian& p);
    void rightThingForTheYear(Pedestrian& p); // what's in people's hands
    void placeCall(Pedestrian& p);      // the police hear from a witness
    void startCall(const World& world, Pedestrian& p); // CallingPolice: with their own phone, or off to find one
    void say(Pedestrian& p, const std::string& line, bool force = false);
    int pointUsers(uint32_t key) const;
    void lookForPoint(const World& world, Pedestrian& p);
    std::vector<DroppedProp> m_dropped;
    uint32_t m_nextScene = 1;
    float m_nextSceneTry = 0.0f;
    glm::vec3 m_player{0.0f};
    glm::vec2 target(const World& world, const Pedestrian& p) const;
    float groundY(const World& world, glm::vec2 p) const;

    redline::physics::PhysicsWorld& m_physics;
    std::vector<std::unique_ptr<redline::physics::HumanoidRig>> m_rigs;
    std::vector<std::unique_ptr<Pedestrian>> m_people;
    std::vector<Disturbance> m_newDisturbances;
    std::vector<PoliceCall> m_calls;
    std::vector<damage::BloodEvent> m_blood;
    std::vector<uint32_t> m_bumped;
    void bloodForHit(const Pedestrian& p, int bone, const damage::HitOutcome& o, const glm::vec3& point,
                     const glm::vec3& dir, damage::Cause cause);
    void applySevers(Pedestrian& p, const glm::vec3& impulse, int bone);
    void stepWounds(const World& world, Pedestrian& p, float dt);
    void stepBurning(const World& world, Pedestrian& p, float dt);
    std::vector<uint32_t> m_reportedIncidents;
    uint32_t m_nextId = 1;
    int m_wentInside = 0;
    int m_bodiesCleared = 0;
    int m_cameOut = 0;
    float m_nextDepartures = 0.0f;
    uint64_t m_rng = 99;
    bool m_started = false;
    float m_time = 0.0f;
};

} // namespace sandbox
