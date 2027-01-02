#pragma once
// The person you play: walks, runs, jumps, and goes limp (ragdolls) when
// knocked down or when you ask, then gets back up.
//
// Pure simulation: nothing in here draws anything. The renderer reads
// bones() to know where to draw each body part.

#include "motion/Emotes.h"
#include "Animation.h"
#include "combat/WeaponPose.h"
#include "dice/DicePose.h"
#include "fight/FightPose.h"
#include "gear/GearPose.h"
#include "motion/ActiveRagdoll.h"
#include "motion/GetUp.h"
#include "water/BoatDeck.h"
#include "water/Swimmer.h"

#include <redline/anim/PoseBlend.h>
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
    // Lying there: get up as soon as he's still enough (as the get-up key does), e.g. once he's out from under someone.
    void getUpSoon() { m_wantsUp = true; }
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
    // The active ragdoll (staggering, falling, down) while state() is Ragdoll.
    const motion::ActiveRagdoll& activeRagdoll() const { return m_active; }

    // Stealth (stealth/). Crouched: slower, lower, quieter and harder to see.
    bool crouched() const { return m_crouched && m_state == State::OnFoot; }
    void setCrouched(bool c) { m_crouched = c; }
    // Head room where he walks (inside an RV or a double-decker lower than he is tall, vehicles/WalkIn.h): his
    // walking capsule shrinks to fit and he stoops, walking, until there's room to straighten up. 0 = all he likes.
    void setHeadroom(float metres) { m_headroom = metres; }
    bool stooping() const { return m_stoop > 0.01f; }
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
    // The same for a seat with nothing to hold (an aircraft's passenger seats): hands rest on the thighs.
    void sitInAsPassenger(const glm::vec3& hips, const glm::quat& rotation);
    // The same, in a given pose (at the wheel: vehicles/Occupants::driving).
    void sitIn(const glm::vec3& hips, const glm::quat& carRotation, const redline::physics::HumanoidPose& pose);
    // Lying face down along `rotation`'s forward, head first, hands out ahead on the levers (the 1903 flyer's
    // pilot, in the hip cradle on the lower wing).
    void lieProne(const glm::vec3& hips, const glm::quat& rotation);
    // Held in a pose the game builds itself (a kart's laid-back seat, a skateboard stance): call every
    // step after enterCar(), with where the feet go and which way the body faces. exitCar() lets go.
    void holdPose(const redline::physics::HumanoidPose& pose, const glm::vec3& feet, const glm::quat& rotation);
    float hipHeight() const; // the pelvis joint's height above the feet standing at rest (m)
    // While "in" (enterCar): the body in any pose, its pelvis at `pelvis` (climbing into a cab).
    void placePosed(const redline::physics::HumanoidPose& pose, const glm::vec3& pelvis, const glm::quat& rotation);
    const redline::physics::HumanoidRig& rig() const { return m_rig; }
    // Gets out standing at `feet`. Faster than a jog: bails out and tumbles.
    void exitCar(const glm::vec3& feet, float yaw, const glm::vec3& carVelocity, bool easeFromPose = false); // ease: from the pose he's in (stepped out), over 0.3 s
    // Thrown out (through the windscreen) by a crash.
    void ejectFromCar(const glm::vec3& hips, const glm::quat& carRotation, const glm::vec3& velocity);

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
        float hipTip = 0.0f;  // radians the pelvis rolls forward too (a sport rider leans from the hips, not only the back)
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
    void stopSwimming(const glm::vec3& feet);
    const water::Swimmer& swimmer() const { return m_swim; }
    water::Swimmer& swimmer() { return m_swim; } // the sim keeps a swimmer in an ice hole (winter S5)
    // How well the feet grip what they stand on (1 = dry ground; bare lake ice
    // ~0.1): starting, stopping and turning can't push harder than this x g. Set each step.
    float footGrip = 1.0f;
    bool swimming() const { return m_state == State::Swimming; }

    State state() const { return m_state; }
    const char* stateName() const;
    // Where each body part is (world space), after the last step.
    const std::array<redline::physics::BoneTransform, redline::physics::BoneCount>& bones() const { return m_bones; }
    glm::vec3 feet() const;
    glm::vec3 velocity() const;
    float jogging() const { return m_jogging; } // 0..1: running with empty hands (they close loosely)
    float yaw() const { return m_yaw; }
    // A good point for the camera to look at (upper chest).
    glm::vec3 focus() const;
    bool onGround() const { return m_controller.onGround(); }
    JPH::BodyID groundBody() const { return m_controller.groundBody(); }
    // Standing on something that turns (a boat's deck): turn with it.
    void turnWith(float yawChange) { m_yaw += yawChange; }
    // Carried along by what he stands in (an aircraft's cabin, set onto the aircraft every step): moved by
    // `move` (world to world, the aircraft's own move this step), turned by `yaw`. On foot only.
    void carry(const glm::mat4& move, float yaw);
    // Bodies the walking capsule passes through (an aircraft's outer hull while he's in its cabin).
    void ignoreBodies(std::vector<JPH::BodyID> bodies) { m_controller.setIgnored(std::move(bodies)); }
    const std::vector<JPH::BodyID>& ignoredBodies() const { return m_controller.ignored(); }
    JPH::BodyID innerBody() const { return m_controller.innerBody(); }
    // His walking capsule's radius (narrower down an aircraft's aisle, his shoulders turned in).
    bool setWalkRadius(float r) { return m_controller.setRadius(r); }
    float walkRadius() const { return m_controller.radius(); }
    float normalWalkRadius() const { return m_controller.settings().radius; }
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
    // First person (set by the game each frame): the body turns with the view, walking, standing or
    // running, and steps sideways or back instead of turning round (as when aiming, at full speed).
    bool faceCamera = false;

    // Hand-to-hand fighting (set before each step by fight/FightSystem.h): the
    // body's fighting pose, a step in with a strike (m/s, world; zero: walk as
    // usual), and rooted: feet planted (mid-throw, choking someone).
    fight::Stance fightStance;
    // A gesture from the emote wheel (motion/Emotes.h), stepped by the game.
    motion::EmotePlay emote;
    // Teo's phone (phone/Phone.h), set by the game each frame: how far it's up
    // (0 pocket .. 1 held), and whether it's at his ear (a call) or held to read.
    float phoneRaise = 0.0f;
    float sayStress = 0.0f; // 0..1: on a word he leans on (a small nod)
    bool saying = false; // speaking a recorded line to somebody in front of him: hands moving, eyes on them (set each frame)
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
    void placeSeated(const glm::vec3& hips, const glm::quat& rotation, const redline::physics::HumanoidPose* pose = nullptr);

    redline::physics::PhysicsWorld& m_world;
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
    // Foot locks (stepOnFoot): a foot that comes down stays where it landed until the stride lifts it, the leg
    // bent to reach it, so the feet don't skate over the ground when the stride and his speed disagree
    // (setting off, stopping, turning, between walk and run). weight eases the lock in and out.
    struct FootLock {
        bool on = false;
        glm::vec3 at{0.0f};
        float weight = 0.0f;
    };
    std::array<FootLock, 2> m_footLock{};
    void lockFeet(float dt);
    float m_time = 0.0f;
    float m_stateTime = 0.0f;
    glm::vec3 m_carried{0.0f};        // the ground's speed when he last stood on it (kept in the air)
    float m_fallSpeed = 0.0f;         // fastest downward speed since leaving the ground
    float m_stillTime = 0.0f;         // ragdoll: how long it has lain still
    float m_landing = 0.0f;           // hardest landing not yet taken (takeLanding)
    bool m_wantsUp = false;
    bool m_crouched = false;
    float m_headroom = 0.0f; // setHeadroom
    float m_stoop = 0.0f;
    // 0 upright .. 1 bent as low as a low inside makes him (eased)
    glm::vec3 m_hideSpot{0.0f};
    float m_crouchBlend = 0.0f;       // 0 standing .. 1 fully crouched (eases between)
    float m_atEase = 0.0f; // 0..1: standing relaxed, limbs hanging straighter than the captured idles
    float m_nod = 0.0f;      // eased `sayStress`
    float m_say = 0.0f;      // 0..1: eased `saying`
    float m_walkTall = 0.0f; // 0..1: walking, arms nearer his sides
    float m_jogging = 0.0f;  // 0..1: running with empty hands
    float m_turnSpeed = 0.0f; // rad/s: how fast he is coming round to the way he's going
    float m_turnLeft = 0.0f;  // radians still to go (his head leads)
    bool m_settling = false;  // let go of the stick: the stride settles into a stand
    redline::anim::PoseInertializer m_settle;
    float m_takedown = 0.0f, m_takedownLength = 1.0f;
    float m_flinch = 0.0f;       // a bullet flinch: brief slow-down
    float m_staggerGuard = 0.0f; // no bullet stagger until this runs out

    // Getting up: blend from where the ragdoll ended to standing (motion
    // capture when the clips are there).
    redline::physics::HumanoidPose m_getUpFrom;
    glm::vec3 m_getUpPelvisFrom{0.0f};
    motion::GetUp m_getUp;
    bool m_mocapGetUp = false;
    // Caught their balance: blend from the ragdoll's last pose back into animation.
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> m_blendFrom{};
    float m_recoverBlend = 1.0f;

    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> m_bones{};

    water::Swimmer m_swim;
    bool m_diving = false;
    water::BoatGrip m_climbGrip;
    float m_climbTime = 0.0f;
    static constexpr float kChestAboveFeet = 1.35f; // the walking capsule's feet hang this far under the swimmer's chest
};

} // namespace sandbox
