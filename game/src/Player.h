#pragma once
// The person you play: walks, runs, jumps, and goes limp (ragdolls) when
// knocked down or when you ask, then gets back up.
//
// Pure simulation: nothing in here draws anything. The renderer reads
// bones() to know where to draw each body part.

#include "motion/Emotes.h"
#include "motion/Carry.h"
#include "motion/Chill.h"
#include "Animation.h"
#include "combat/WeaponPose.h"
#include "dice/DicePose.h"
#include "fight/FightPose.h"
#include "gear/GearPose.h"
#include "motion/ActiveRagdoll.h"
#include "motion/GetUp.h"
#include "water/BoatDeck.h"
#include "water/Swimmer.h"

#include <redline/anim/MotionMatching.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/Humanoid.h>

#include <vector>

#include <array>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>

namespace sandbox {

// What the person at the keyboard wants this step.
struct PlayerInput {
    glm::vec2 move{0.0f};     // x = right, y = forward, each -1..1 (relative to the camera)
    float cameraYaw = 0.0f;   // radians: which way the camera looks (0 = toward -Z)
    bool sprint = false;
    bool walk = false;
    bool jump = false;        // pressed this step
    bool toggleRagdoll = false;
    bool crouch = false;      // pressed this step: crouch (sneak) or stand back up
};

// How much of his pace is left wading through `sink` m of snow and `mud` (0..1) soft ground.
float sinkSpeedScale(float sink, float mud);
// How much of his pace is left wading with `depth` m of water over his feet:
// ankle-deep barely slows him, knee-deep is a slog, waist-deep about a
// third of a jog (~1 m/s), chest-deep he's nearly swimming.
float wadeSpeedScale(float depth);
// The swimming body: treading water upright (pace 0) to a flat-out front
// crawl (pace 1); `stroke` turns the arms over (2 pi a full cycle). The lie
// (how far he tips forward) goes to poseToWorld separately.
redline::physics::HumanoidPose swimPose(float stroke, float pace, float time);

class Player {
public:
    enum class State { OnFoot, Ragdoll, GettingUp, InCar, Hidden, Swimming, Climbing };

    Player(redline::physics::PhysicsWorld& world, const redline::physics::HumanoidRig& rig, const glm::vec3& feet,
           float yaw);

    // Before the physics step: movement, muscles, decisions.
    void step(const PlayerInput& input, float dt);
    // After the physics step: read back where the ragdoll ended up.
    void afterPhysics();
    void teleport(const glm::vec3& feet, float yaw);

    // Knocks the player over, flying off with this extra velocity (m/s).
    void knockDown(const glm::vec3& push);
    bool stayDown = false; // dead (wasted): the body lies there until the game moves him on
    bool pinned = false;   // held down (someone on top of him in a fight: fight/FightSystem.h): no getting up
    // A hit the body may stagger from and catch itself (a shove, a punch, a
    // bullet): an active ragdoll steps to keep its balance, or goes down.
    void stagger(const motion::Hit& hit);
    // Teo shot (by the police or anyone else). He is tougher than the people
    // on the street: a round to the body makes him flinch and slows him for a
    // moment but he keeps his feet and can shoot back or run; only a hit to
    // the legs or head (`knocks`) staggers him, at most once every couple of
    // seconds, and lying down he isn't kept pinned by more hits. Returns true
    // if it staggered him.
    bool shot(const motion::Hit& hit, bool knocks);
    // Seconds left of the brief slow-down from the last flinch (0 = none).
    float flinch() const { return m_flinch; }
    // Where he's been hit since the game last looked (blood on his clothes, bruises:
    // CharacterGrime). The game empties it. point = zero: the bone's middle.
    struct HitMark {
        glm::vec3 point{0.0f};
        int bone = 2;
        bool bullet = false;
        float severity = 0.5f;
    };
    std::vector<HitMark> hitMarks;
    // Seconds before another bullet can stagger him.
    float staggerGuard() const { return m_staggerGuard; }
    // Thrown at this speed or more (m/s) counts as a hard hit: a slow, hurt get-up
    // and a few dazed, weaving steps after.
    static constexpr float kHardHit = 6.5f;
    bool hardHit() const { return m_hitSpeed >= kHardHit; }
    // Seconds of dazed walking left after a hard hit (0: clear-headed).
    float dazed() const { return m_dazed; }
    // The active ragdoll (staggering, falling, down) while state() is Ragdoll.
    const motion::ActiveRagdoll& activeRagdoll() const { return m_active; }

    // Stealth (stealth/). Crouched: slower, lower, quieter and harder to see.
    bool crouched() const { return m_crouched && m_state == State::OnFoot; }
    void setCrouched(bool c) { m_crouched = c; }
    // Hiding (in a dumpster): the body is out of sight and the walking
    // capsule waits out of the way until you climb out at `feet`.
    void hide(const glm::vec3& spot, float yaw);
    void unhide(const glm::vec3& feet, float yaw);
    // A takedown from behind: for `seconds` the player holds still, arms
    // locked round someone's neck (or swinging what's in their hand).
    void startTakedown(float yaw, float seconds);
    bool inTakedown() const { return m_takedown > 0.0f; }

    // Cars. While in one, the body sits in the seat (call sitIn every step
    // with where the seat is) and the walking capsule waits out of the way.
    void enterCar();
    void sitIn(const glm::vec3& hips, const glm::quat& carRotation);
    // Held in a pose the game builds itself (a kart's laid-back seat, a skateboard stance): call every
    // step after enterCar(), with where the feet go and which way the body faces. exitCar() lets go.
    void holdPose(const redline::physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& rotation);
    float hipHeight() const; // the pelvis joint's height above the feet standing at rest (m)
    // While "in" (enterCar): the body in any pose, its pelvis at `pelvis` (climbing into a cab).
    void placePosed(const redline::physics::HumanoidPose& pose, const glm::vec3& pelvis, const glm::quat& rotation);
    const redline::physics::HumanoidRig& rig() const { return m_rig; }
    // Gets out standing at `feet`. Faster than a jog: bails out and tumbles.
    void exitCar(const glm::vec3& feet, float yaw, const glm::vec3& carVelocity);
    // Thrown out (through the windscreen) by a crash.
    void ejectFromCar(const glm::vec3& hips, const glm::quat& carRotation, const glm::vec3& velocity);
    // Thrown off a bike, a foot caught on its pedal or peg (side 0 left, 1 right):
    // for up to `seconds` the foot is held to `snagAt` (the game keeps it on the
    // bike as it goes), so the body whips round it or the bike drags him, until
    // it tears free. The last ride's feet say where they were.
    void snagFoot(int side, float seconds);
    bool footSnagged() const { return m_snagTime > 0.0f; }
    void releaseFoot() { m_snagTime = 0.0f; }
    glm::vec3 snagAt{0.0f};
    const glm::vec3& lastRideFoot(int side) const { return side == 0 ? m_rideFootL : m_rideFootR; }

    // On a bike (fleet F1): in the InCar state (enterCar first), placed every step with the hips on
    // the saddle, hands on the grips and feet on the pedals as they turn (world positions). `crouch`
    // tips the body forward from the hips (0 upright town bike .. 1 tucked on the drops); `standing`
    // lifts the hips off the saddle (out of the saddle sprinting, or over the bike on a jump).
    struct BikeRide {
        glm::vec3 hips{0.0f};
        glm::quat rotation{1, 0, 0, 0}; // the bike's
        glm::vec3 handL{0.0f}, handR{0.0f}, footL{0.0f}, footR{0.0f};
        float crouch = 0.2f;
        float standing = 0.0f;
        float upright = 0.0f; // 1 = stood bolt upright on a scooter's deck (the body hardly tips toward the bars)
        float lookYaw = 0.0f; // the head turned toward where the camera looks (radians, relative to the bike)
    };
    void rideBike(const BikeRide& ride);

    // In deep water (water milestone 5). Set `water` (the sea the swimmer floats in) and `swimBottom`
    // (the lake bed's height under the player) before each step; the game decides when they go in
    // (startSwimming: from their feet, a fall or a ragdoll) and when they find their feet or climb out
    // (stopSwimming: standing at `feet`). Crouch dives and comes back up.
    water::WaterSampler* water = nullptr;
    float swimBottom = -1000.0f;
    void startSwimming();
    // Climbing over a parked car (jump at its side, its bonnet or its boot):
    // `path` = his feet at the start, up on its top at the near edge, at the
    // far edge, and landed on the other side. `low`: a slide across a bonnet
    // or boot on one hip; otherwise a clamber over the roof (hands down, a
    // knee up, across, off). Takes `seconds`; nothing else moves him meanwhile.
    void clamberOver(const std::array<glm::vec3, 4>& path, float seconds, bool low);
    bool clambering() const { return m_clamberT >= 0.0f; }
    void stopSwimming(const glm::vec3& feet);
    const water::Swimmer& swimmer() const { return m_swim; }
    water::Swimmer& swimmer() { return m_swim; } // the sim keeps a swimmer in an ice hole (winter S5)
    // How well the feet grip what they stand on (1 = dry ground; bare lake ice
    // ~0.1): starting, stopping and turning can't push harder than this x g. Set each step.
    float footGrip = 1.0f;
    // What the feet sink into, set each step: snow depth (m) off the paved
    // ground, and soft wet ground (0 firm .. 1 mud after days of rain). Deep
    // snow and mud slow him down and he high-steps through them.
    float footSink = 0.0f;
    float mud = 0.0f;
    // Water over his feet (m) when he's standing in the lake, a river or a
    // flooded street (0 dry). Set each step: he wades, arms up out of it.
    float wadeDepth = 0.0f;
    // A bag carried by its handles (a loot duffel, a bag someone gave him),
    // set by the game each frame. It hangs from his right hand, or his left
    // while a gun is out (`handBagGunOut`); the arm hangs straight with the
    // weight and he leans away from it.
    // Knocked off his feet with a gun out and the aim or trigger held (set by the
    // game each step): the gun arm stays out at `downAimAt` and he can fire.
    bool aimWhileDown = false;
    glm::vec3 downAimAt{0.0f};
    bool handBag = false;
    bool handBagGunOut = false;
    float handBagKg = 18.0f;
    // A carcass over his shoulders (the fireman's carry, motion/Carry.h), set by
    // the game each step: he walks heavy (no sprint, no jump), both hands on
    // its legs. carryFrame() says where to pose the carcass (after step()).
    bool shoulderCarry = false;
    float shoulderCarryKg = 60.0f;
    float shoulderCarryLift = 1.0f; // 0..1 heaving it up off the ground (he dips and rises)
    float carryBlend() const { return m_carry.blend; }
    motion::CarryFrame carryFrame() const { return motion::shoulderCarryFrame(m_bones, m_rig, m_carry); }
    // Which hand has it (+1 right, -1 left) and how far the carry is posed (0..1).
    int bagSide() const { return m_bagSide; }
    float bagBlend() const { return m_bagBlend; }
    float bagSwing() const { return m_bagSwing; } // the bag's swing fore and aft (rad)
    bool swimming() const { return m_state == State::Swimming; }

    State state() const { return m_state; }
    const char* stateName() const;
    // Where each body part is (world space), after the last step.
    const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones() const { return m_bones; }
    glm::vec3 feet() const;
    glm::vec3 velocity() const;
    float yaw() const { return m_yaw; }
    // A good point for the camera to look at (upper chest).
    glm::vec3 focus() const;
    bool onGround() const { return m_controller.onGround(); }
    JPH::BodyID groundBody() const { return m_controller.groundBody(); }
    // Standing on something that turns (a boat's deck): turn with it.
    void turnWith(float yawChange) { m_yaw += yawChange; }
    // Boats B1: climbing aboard from the water at a grip on the gunwale (motion/ClimbAboard.h, ~3.2 s).
    // The game keeps `climbFrame` (the boat's hull frame to world) up to date every step.
    void climbAboard(const water::BoatGrip& grip, const glm::mat4& deckToWorld);
    bool climbing() const { return m_state == State::Climbing; }
    float climbTime() const { return m_climbTime; }
    const water::BoatGrip& climbGrip() const { return m_climbGrip; }
    glm::mat4 climbFrame{1.0f};
    glm::vec3 climbFrameVelocity{0.0f}; // the deck where he steps onto it (world)
    // Standing at `feet` on something already moving at `velocity` (a boat's deck).
    void teleportMoving(const glm::vec3& feet, float yaw, const glm::vec3& velocity);
    const LocomotionState& locomotion() const { return m_loco; } // stride phase (footsteps)

    // What's in the player's hands and whether they're aiming (set by the
    // combat system before each step). While aiming, the body faces
    // weaponHold.aimYaw and strafes instead of turning to run.
    combat::WeaponHold weaponHold;
    float aimYaw = 0.0f; // radians, same convention as yaw()

    // Hand-to-hand fighting (set before each step by fight/FightSystem.h): the
    // body's fighting pose, a step in with a strike (m/s, world; zero: walk as
    // usual), and rooted: feet planted (mid-throw, choking someone).
    fight::Stance fightStance;
    // A gesture from the emote wheel (motion/Emotes.h), stepped by the game.
    motion::EmotePlay emote;
    // Teo's phone (phone/Phone.h), set by the game each frame: how far it's up
    // (0 pocket .. 1 held), and whether it's at his ear (a call) or held to read.
    float phoneRaise = 0.0f;
    bool phoneAtEar = false;
    // The phone's camera app: 0 off, 1 rear camera (he faces phoneCameraYaw and holds it
    // up at the eye), 2 selfie (he faces phoneCameraYaw, his right arm out to phoneCameraAt,
    // his left hand doing selfiePose).
    int phoneCamera = 0;
    float phoneCameraYaw = 0.0f; // radians, same convention as yaw()
    glm::vec3 phoneCameraAt{0.0f};
    int selfiePose = 0;
    // Equipment in his hands (gear/GearPose.h), set by the game each frame; applyGearHold
    // writes back where the tool's grip is. gearAim: binoculars / camera up or the
    // flashlight pointed: he faces aimYaw and steps carefully, like aiming.
    gear::GearHold gearHold;
    // Chilling (motion/Chill.h): left alone chillAfter seconds (the game uses kChillAfter) he settles into
    // a pose that fits the spot. For the camera and HUD: how long he's been
    // left alone, and how far into the settled pose he is (0..1).
    float stillFor() const { return m_stillFor; }
    // Off (< 0) unless the game turns it on: scripted scenes and tests keep him where he's put.
    float chillAfter = -1.0f;
    bool chillCanSit = true; // the game says where he may sit down (not out in the road)
    float chillBlend() const { return m_chillSpot.pose != motion::Chill::None ? m_chillBlend : 0.0f; }
    const motion::ChillSpot& chillSpot() const { return m_chillSpot; }
    // Sitting with his phone out (the phone is drawn in his hand).
    float chillPhone() const { return m_chillSpot.pose == motion::Chill::SitGround ? chillBlend() : 0.0f; }
    bool gearAim = false;
    glm::vec3 fightDrive{0.0f};
    bool fightRooted = false;
    // Round a dice game (set before each step by dice/DiceSystem.h): how he's
    // crouched, and which way he faces while he is.
    dice::DiceStance diceStance;
    float diceYaw = 0.0f;

    // How the body is doing (set before each step from body/Body.h's effects).
    struct BodyMods {
        float speed = 1.0f;     // times normal
        bool canSprint = true;  // winded or a broken leg: no
        bool canJump = true;
        float limp = 0.0f;      // 0..1: a stiff, dipping leg
        bool limpLeft = false;
        float stagger = 0.0f;   // 0..1: drunk weaving
        bool frozen = false;    // doubled over (retching): can't move for a moment
    };
    BodyMods body;
    // The hardest landing since the last call (m/s downward; 0: none worth noting).
    float takeLanding() { const float l = m_landing; m_landing = 0.0f; return l; }
    // The ragdoll's bodies while it is active (so the player's own bullets skip them).
    const redline::physics::HumanoidRagdoll& ragdoll() const { return m_ragdoll; }

private:
    void stepOnFoot(const PlayerInput& input, float dt);
    void stepRagdoll(const PlayerInput& input, float dt);
    void stepGettingUp(float dt);
    void stepSwimming(const PlayerInput& input, float dt);
    void stepClimbing(float dt);
    void startRagdoll(const glm::vec3& velocity);
    void startStagger();
    void recoverFromStagger();
    void startGettingUp();
    void placeSeated(const glm::vec3& hips, const glm::quat& rotation);

    redline::physics::PhysicsWorld& m_world;
    float m_stillFor = 0.0f, m_chillBlend = 0.0f, m_chillTime = 0.0f;
    motion::ChillSpot m_chillSpot;
    const redline::physics::HumanoidRig& m_rig;
    redline::physics::CharacterController m_controller;
    redline::physics::HumanoidRagdoll m_ragdoll;
    motion::ActiveRagdoll m_active;

    State m_state = State::OnFoot;
    float m_yaw = 0.0f;               // facing, radians (0 = facing +Z)
    float m_cameraBlend = 0.0f;       // how far into the phone-camera hold (0..1)
    int m_cameraMode = 0;             // the last phone-camera mode (held while blending out)
    glm::vec3 m_horizontalVelocity{0.0f};
    LocomotionState m_loco;
    redline::anim::MotionMatcher m_matcher; // everyday movement (motion/Matching.h)
    float m_matchBlend = 0.0f;              // 0 cycles .. 1 motion matching
    glm::vec2 m_lastGoal{0.0f};
    bool m_footDown[2] = {false, false};
    float m_highStep[2] = {0.0f, 0.0f}; // each leg's lift out of deep snow or mud (eased)
    float m_snagTime = 0.0f;
    int m_snagSide = 1;
    glm::vec3 m_rideFootL{0.0f}, m_rideFootR{0.0f};
    int m_bagSide = 1;
    float m_bagBlend = 0.0f;
    float m_bagSwing = 0.0f, m_bagSwingVel = 0.0f; // the bag's pendulum (rad), pushed by his steps
    motion::ShoulderCarry m_carry;
    float m_carryLastYaw = 0.0f, m_carryLastSpeed = 0.0f;
    float m_wadeArms = 0.0f;            // 0 arms down .. 1 held up out of waist-deep water (eased)
    float m_time = 0.0f;
    float m_stateTime = 0.0f;
    glm::vec3 m_carried{0.0f};        // the ground's speed when he last stood on it (kept in the air)
    float m_fallSpeed = 0.0f;         // fastest downward speed since leaving the ground
    float m_stillTime = 0.0f;         // ragdoll: how long it has lain still
    float m_landing = 0.0f;           // hardest landing not yet taken (takeLanding)
    bool m_wantsUp = false;
    bool m_crouched = false;
    glm::vec3 m_hideSpot{0.0f};
    float m_crouchBlend = 0.0f;       // 0 standing .. 1 fully crouched (eases between)
    float m_takedown = 0.0f, m_takedownLength = 1.0f;
    float m_flinch = 0.0f;       // a bullet flinch: brief slow-down
    float m_staggerGuard = 0.0f; // no bullet stagger until this runs out
    float m_hitSpeed = 0.0f;     // how fast the last knock-down threw him (m/s)
    float m_dazed = 0.0f;        // dazed walking left (s)

    // Getting up: blend from where the ragdoll ended to standing (motion
    // capture when the clips are there).
    redline::physics::HumanoidPose m_getUpFrom;
    glm::vec3 m_getUpPelvisFrom{0.0f};
    motion::GetUp m_getUp;
    bool m_mocapGetUp = false;
    // Caught their balance: blend from the ragdoll's last pose back into animation.
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> m_blendFrom{};
    float m_recoverBlend = 1.0f;
    std::array<glm::vec3, 4> m_clamberPath{};
    float m_clamberT = -1.0f, m_clamberSeconds = 1.0f; // -1: not climbing over anything
    bool m_clamberLow = false;
    void stepClamber(float dt);

    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> m_bones{};

    water::Swimmer m_swim;
    bool m_diving = false;
    water::BoatGrip m_climbGrip;
    float m_climbTime = 0.0f;
    static constexpr float kChestAboveFeet = 1.35f; // the walking capsule's feet hang this far under the swimmer's chest
};

} // namespace sandbox
