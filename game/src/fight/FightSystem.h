#pragma once
// Hand-to-hand fighting, for the player and for the people of Kaskaw.
//
//   * Teo fights in a martial art (fight/Styles.h): strike (left mouse) and
//     kick (Z) chain into that style's combos; hold aim (right mouse) to
//     guard, and a guard raised just as a blow comes in parries it and opens
//     a counter; jump while guarding slips. Sprinting in throws the style's
//     running attack. Tap F at someone to shove them, hold F to grab them
//     (the clinch): strike for knees, kick to throw or take them down
//     (grapplers end up on top: ground and pound, or kick for a choke or an
//     arm lock), F to slam them into a wall or a car when one is close.
//     A bat or a knife in the hand swings through the same system.
//   * Bodies, not hit points (fight/Impact.h): every blow's force comes from
//     the move's mass and speed, the attacker's balance and how fast the two
//     were closing; head shots spin the head and a chin decides whether that
//     rocks, drops or switches someone off; body shots under the right ribs
//     fold people a beat later; leg kicks make them limp, then buckle. Blocks
//     cost balance and batter the arms; big misses pull you off balance.
//     Defence has shape: slip (left/right + dodge) beats straight punches,
//     duck (dodge alone) beats hooks and high kicks but walks into uppercuts
//     and knees, pull (back + dodge) beats anything that doesn't step in;
//     guard + kick raises the shin to check a leg kick; the holster key feints.
//   * Weapons change hands: grab someone holding a knife, bat or gun (police
//     officers too) to take it off them, and brawlers grab for the gun in
//     your hand when they get close (mash strike to keep it). Guns that hit
//     the ground can go off.
//   * People fight back or don't, by temperament: cowards run, hotheads
//     square up when you bump them and swing when you hit them, a few are
//     trained fighters with a style of their own. Strangers get into it with
//     each other on the street now and then, and crowds gather to watch and
//     film. Every blow lands through the wound model and the active ragdolls
//     (stagger, catch the balance, go down, get up and come back), and the
//     witnesses call the police on you through the usual reports.
//
// Pure simulation, stepped by Simulation at 60 Hz before the player moves.

#include "fight/FightPose.h"
#include "fight/Impact.h"
#include "fight/Styles.h"
#include "Pedestrians.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {
class Player;
class CarSystem;
struct CarModelData;
namespace combat {
class Combat;
}
} // namespace sandbox

namespace sandbox::fight {

struct FightInput {
    bool strike = false;      // pressed this step (left mouse)
    bool kick = false;        // pressed this step (Z)
    bool guard = false;       // held (right mouse)
    bool dodge = false;       // pressed this step (jump): slips when guarding
    bool grab = false;        // F went down this step
    bool grabHeld = false;    // F is held
    bool nextStyle = false;   // pressed: the next martial art
    bool feint = false;       // pressed (the holster key with fists up): show a strike, pull it back
    bool sprint = false;
    glm::vec2 move{0.0f};     // as PlayerInput::move
    float cameraYaw = 0.0f;
};

// How people are wired: who runs, who swings back.
enum class Temper : uint8_t { Coward, Average, Hothead, Trained };

// One person's hit on the player (the simulation applies it: health, body, HUD arrow, stagger).
struct PlayerHit {
    float damage = 0.0f;
    int zone = 1;             // body::HitZone: 0 head, 1 torso, 2 arm, 3 leg
    glm::vec3 from{0.0f};     // the attacker's hand or foot
    uint32_t source = 0;      // the attacker (pedestrian id)
    glm::vec3 impulse{0.0f};  // N·s
    bool knockdown = false;
    bool gun = false;         // a shot (red arrow), not a blow (yellow)
    bool blade = false;
    bool held = false;        // he's held up (in a clinch, pinned, on his back): no stagger from it
};

struct FightEvents {
    std::vector<PlayerHit> playerHits;
    std::vector<Disturbance> disturbances; // crime ones get the player's description
    int officersHit = 0;
    std::vector<std::string> messages;
};

// A weapon lying on the ground (dropped, knocked out of a hand). Walk over it to pick it up.
struct Pickup {
    uint8_t weapon = 0;   // combat::WeaponId
    int rounds = 0;
    glm::vec3 position{0.0f}, velocity{0.0f};
    float yaw = 0.0f, spin = 0.0f, tilt = 0.0f;
    bool resting = false;
    bool checkedMisfire = false;
    float age = 0.0f;
    // Drop safety (rolled when it's dropped): most modern guns have a firing-pin block and
    // won't fire however they land; old revolvers, cheap pistols and open-bolt SMGs can.
    bool dropSafe = true;
    bool chambered = true;
};
// The chance a dropped gun fires when it lands at `smack` m/s (head height onto concrete is ~5).
float dropFireChance(int weapon, bool dropSafe, bool chambered, float smack);
// The share of guns of that kind on the street that are drop safe.
float dropSafeShare(int weapon);

// Something worth a line of dialogue over someone's head ("You wanna go?").
struct Bark {
    uint32_t who = 0;     // pedestrian id (0 = Teo)
    std::string line;
    float time = 0.0f;
};

class FightSystem {
public:
    struct Context {
        PedestrianSystem& peds;
        Player& player;
        combat::Combat& combat;
        CarSystem& cars;
        const std::vector<CarModelData>& carModels;
        redline::physics::PhysicsWorld& physics;
        const World& world;
        bool playerOnFoot = true;  // not in a car, not hiding
        float time = 0.0f;
    };

    FightSystem();

    // Before the player moves: the player's moves, everyone else's, hits landing.
    void step(const FightInput& input, Context& ctx, float dt, FightEvents& out);
    // After physics: weapons on the ground fall, bounce, go off, get picked up.
    void afterPhysics(Context& ctx, float dt, FightEvents& out);
    void clear();

    // --- The player ---
    StyleId style() const { return m_style; }
    void setStyle(StyleId s) { m_style = s; }
    const Stance& playerStance() const { return m_me.stance; }
    float stamina() const { return m_me.stamina; }
    bool playerFighting() const;             // squared up, striking, holding someone
    // The key prompt to show ("F  Grab", "F  Slam into the wall"), "" for none.
    const std::string& prompt() const { return m_prompt; }
    bool takesGrabKey() const { return !m_prompt.empty(); } // F belongs to the fight this step
    // The last named combo that landed and when (for the HUD).
    const std::string& lastCombo() const { return m_lastCombo; }
    float lastComboTime() const { return m_lastComboTime; }
    int hitStreak() const { return m_streak; }
    // Teo's body this fight (balance, chin, liver, legs), and anyone else's (nullptr if they've never been hit).
    const FightBody& playerBody() const { return m_bodies.at(0); }
    const FightBody* bodyOf(uint32_t pedId) const;
    // Tests: a fresh body for someone (no marks, balance or wind lost from an earlier fight).
    void forgetBody(uint32_t pedId) { m_bodies.erase(pedId); }
    FightBody& bodyFor(uint32_t pedId); // creates one (chin from who they are)
    // Game time passes away from fights (sleep, a skip): bodies heal.
    void heal(float hours);
    // A weapon struggle: 0..1 how close you are to keeping it (-1 none).
    float struggle() const;
    // The current target (pedestrian id, 0 = none) for the HUD's marker.
    uint32_t lockedTarget() const { return m_me.target; }

    // What's happened in fights so far (checks and the dev menu read these).
    struct Stats {
        int parries = 0, dodges = 0, counters = 0, catches = 0, sprawls = 0, feintsBitten = 0, reads = 0, checks = 0;
        // Someone getting hold of Teo (and him getting out of it).
        int clinchesOnTeo = 0, pinsOnTeo = 0, takedownsOnTeo = 0, mountsOnTeo = 0, chokesOnTeo = 0, submissionsOnTeo = 0;
        int teoEscapes = 0, teoReversals = 0, teoChokedOut = 0, teoKneesInClinch = 0;
        // Guns in a fight.
        int gunStruggles = 0, gunsTaken = 0, gunsKept = 0, struggleShots = 0, dropShots = 0;
        // The ground ladder.
        int passes = 0, lostPosition = 0, sweptTeo = 0, teoSweeps = 0, subsDefended = 0, subsFinished = 0, guardRecovered = 0;
    };
    // Someone has hold of Teo: tied up standing (the clinch), pinned against a wall or a car,
    // sat on top of him on the ground (the mount), or choking him. While it lasts he fights
    // the hold, not the person: hand fighting for inside position standing, bridging and
    // shrimping on his back, prying at the arm round his neck.
    // (Guard: he's on his back but has them between his legs: far safer than the mount, and he
    // can sweep, submit or stand back up from it.)
    enum class Hold : uint8_t { None, Clinch, Pinned, Mounted, Choked, Guard };
    // The ladder on the ground, worst to best for whoever's on top: inside the other's guard,
    // half guard, side control, the mount, the back. Each rung up is harder to hold and
    // gives better strikes and submissions.
    enum class GroundPos : uint8_t { Guard, HalfGuard, SideControl, Mount, Back };
    static const char* groundName(GroundPos g);
    // Teo on top of someone on the ground: where he is on the ladder, and how far through
    // the next pass he is (0..100).
    bool teoOnTop() const { return m_me.act == Act::Ground; }
    GroundPos teoGround() const { return m_gpos; }
    float teoPass() const { return m_gpass; }
    // Tests: Teo on top of someone fighting him, at rung `g`.
    bool startGround(uint32_t pedId, GroundPos g);
    Hold playerHold() const { return m_ctl.hold; }
    uint32_t playerHeldBy() const { return m_ctl.by; }
    // -100 (Teo's way out) .. +100 (they finish it: the takedown, the slam, the choke).
    float holdPosition() const { return m_ctl.position; }
    float chokeDepth() const { return m_ctl.choke; } // 0..1: at 1 Teo's out
    float blackout() const;                           // 0..1 how dark the edges go (a choke sinking in, choked out)
    // Tests: put pedestrian `pedId` (already fighting Teo) on him in hold `h` now.
    bool startHold(uint32_t pedId, Hold h);
    const Stats& stats() const { return m_stats; }
    MoveId playerMove() const { return m_me.move; }
    float playerCounterWindow() const { return m_me.counterWindow; }
    bool playerHoldsLeg() const { return m_me.caught > 0.0f; }
    // Everyone fighting Teo right now (pedestrian ids).
    std::vector<uint32_t> fightingPlayer() const;
    // Tests and the dev menu: make a fighter throw `move` now (false if they aren't fighting or are busy).
    bool forceMove(uint32_t pedId, MoveId move);
    // Tests: someone's style and temper as a fighter.
    void setFighter(uint32_t pedId, StyleId style, Temper temper, float skill);

    // --- The world ---
    const std::vector<Pickup>& pickups() const { return m_pickups; }
    void clearPickups() { m_pickups.clear(); }
    // safe: -1 = like the guns on the street (dropSafeShare), 0 = an old/cheap gun without a firing-pin block, 1 = drop safe.
    void dropWeapon(uint8_t weapon, int rounds, const glm::vec3& at, const glm::vec3& velocity, int safe = -1);
    std::vector<Bark> takeBarks() { std::vector<Bark> b; b.swap(m_barks); return b; }
    Temper temper(const Pedestrian& p) const;
    StyleId styleOf(const Pedestrian& p) const;
    int brawlers() const { return int(m_npcs.size()); }
    // Everyone squaring up to, arguing with or swinging at Teo (pedestrian ids),
    // for the HUD's yellow edge hue.
    void playerFoes(std::vector<uint32_t>& out) const
    {
        for (const Fighter& f : m_npcs)
            if (f.targetIsPlayer || f.holdingPlayer || f.heldByPlayer)
                out.push_back(f.id);
    }

    // --- Starting fights (the street does this by itself; the dev menu and tests call these) ---
    // Two strangers near `near` start arguing, then trade blows. True if found.
    bool startStreetFight(PedestrianSystem& peds, const glm::vec3& near, float minDist = 0.0f, float radius = 40.0f);
    // Two people who know each other (a feud: memory/Feuds.h) square up and trade blows.
    // What they say is up to the caller. False if either can't fight right now.
    bool startFeudFight(Pedestrian& a, Pedestrian& b);
    // Everyone (up to `count`) near `near` piles into a brawl; some go for the player.
    int startBrawl(PedestrianSystem& peds, const glm::vec3& near, int count, float radius = 25.0f);
    // Someone near `near` picks a fight with the player (weapon: combat::WeaponId, 0 = fists).
    bool pickFightWithPlayer(PedestrianSystem& peds, const glm::vec3& near, uint8_t weapon, float radius = 30.0f);
    // A pedestrian starts fighting `target` (0 = the player).
    void engage(Pedestrian& p, uint32_t target, bool targetIsPlayer, bool argueFirst);
    // Someone who just saw Teo's weapon: a tough guy close by (trained, or a hothead
    // half the time) who isn't being aimed at goes for it instead of running. True if
    // they did (they're now in the fight; the gun grab happens at arm's length).
    bool tryDisarm(Pedestrian& p, const glm::vec3& playerFeet, bool aimedAt, bool gun);

    bool enabled = true;
    bool ambient = true;       // strangers fight on the street now and then
    float ambientEvery = 150.0f; // seconds, about

private:
    enum class Act : uint8_t { Idle, Strike, Block, Slip, Clinch, Held, Ground, Struggle, Argue, Stunned, Slam };
    struct Fighter {
        uint32_t id = 0;              // pedestrian id (0 = the player)
        StyleId style = StyleId::Street;
        Temper temper = Temper::Average;
        Act act = Act::Idle;
        MoveId move = MoveId::Jab;
        float mt = -1.0f;             // seconds into `move` (-1: not throwing one)
        float t = 0.0f;               // seconds into the act
        bool landed = false;          // this move already hit (or missed)
        bool finisher = false, counter = false;
        bool feint = false;           // this move is only shown, then pulled back
        uint8_t dodge = 0;            // Act::Slip: 0 slip sideways, 1 duck, 2 pull back
        uint8_t counterKind = 0;      // what opened counterWindow: 0 parry, 1 slip, 2 duck, 3 pull back, 4 caught kick
        float caught = 0.0f;          // seconds left holding someone's kicking leg
        uint32_t caughtId = 0;        // whose (pedestrian id; 0 = Teo's leg)
        float legCaught = 0.0f;       // seconds left hopping with our own leg caught
        MoveId seenMove = MoveId::Count; // Teo's last move at us, and how many times running (people read spam)
        int seenRepeat = 0;
        float checkT = -1.0f;         // seconds the shin has been up checking (-1: not)
        std::string presses;          // the combo so far
        float comboWindow = 0.0f;     // seconds left to carry the combo on
        int queued = -1;              // a press waiting: 'L' or 'K'
        float guardSince = 0.0f;      // seconds the guard has been up
        bool guarding = false;
        float slipDir = 0.0f;
        float stamina = 100.0f;
        float stun = 0.0f;            // seconds left reeling (can't act)
        float counterWindow = 0.0f;   // seconds: a parry opened a counter
        uint32_t target = 0;          // pedestrian id (or 0 with targetIsPlayer)
        bool targetIsPlayer = false;
        uint32_t holding = 0;         // clinch/ground: whom (pedestrian id; 0 + holdingPlayer = Teo)
        bool holdingPlayer = false;
        uint32_t heldBy = 0;          // in someone's clinch
        bool heldByPlayer = false;
        float holdTime = 0.0f;
        int mash = 0;                 // presses during a struggle
        bool struggleForMine = false; // the weapon fought over is the player's
        // AI
        float think = 0.0f, cooldown = 0.0f, circle = 1.0f, aggression = 0.6f, skill = 0.4f, courage = 0.5f;
        float argueFor = 0.0f;
        float shootIn = 1.0f;
        int brawl = 0;                // which fight they're in
        int side = 0;                 // brawls: who's on whose side
        float lastSeen = 0.0f;
        // The slam: where the head meets the wall or the car.
        glm::vec3 slamPoint{0.0f}, slamNormal{0.0f};
        uint32_t slamCar = 0;
        glm::vec3 slamFrom{0.0f};
        Stance stance;
    };
    // Where a blow is headed and what the person in front did about it.
    struct Defence {
        bool avoided = false;
        float blocked = 0.0f;
        bool checked = false;
        float clean = 1.0f;
        bool walkedIn = false; // ducked into an uppercut, rolled into a hook
        bool sprawl = false;   // a takedown stuffed
        bool caught = false;   // a body kick caught under the arm
        std::string what;
    };
    Defence defend(const Fighter& def, bool facing, const MoveInfo& mi, MoveId move, float dist, float stamina) const;
    StrikeIn strikeOf(const Fighter& a, MoveId move, float closing) const;
    void sprawled(Fighter& shooter, Context& ctx);
    void kickCaught(Fighter& kicker, Fighter& catcher, Context& ctx);
    struct Brawl {
        int id = 0;
        glm::vec3 centre{0.0f};
        bool player = false;   // the player's in it
        bool ambient = false;  // strangers on the street
        float started = 0.0f;
        std::vector<uint32_t> crowd; // people watching
    };
    struct EnvTarget {
        bool found = false;
        glm::vec3 point{0.0f}, normal{0.0f};
        uint32_t car = 0;
        std::string what;
    };

    Fighter* npc(uint32_t id);
    void stepPlayer(const FightInput& in, Context& ctx, float dt, FightEvents& out);
    void stepNpc(Fighter& f, Pedestrian& p, Context& ctx, float dt, FightEvents& out);
    void startMove(Fighter& f, MoveId m, bool finisher, const std::string& combo);
    float moveLength(const Fighter& f) const;
    float speedOf(const Fighter& f) const;
    void land(Fighter& f, Context& ctx, FightEvents& out);
    bool hitPed(Fighter& attacker, Pedestrian& victim, const MoveInfo& mi, Context& ctx, FightEvents& out, float scale);
    void hitPlayer(Fighter& attacker, Pedestrian& who, const MoveInfo& mi, Context& ctx, FightEvents& out);
    void release(Fighter& f, Context& ctx);
    void endFight(Pedestrian& p, Fighter& f, Context& ctx, bool flee);
    EnvTarget findEnvironment(const Pedestrian& victim, Context& ctx) const;
    Pedestrian* candidateInFront(Context& ctx, float range, float cosCone) const;
    void bark(uint32_t who, const std::string& line, float time);
    void stepAmbient(Context& ctx, float dt);
    void stepCrowds(Context& ctx, float dt);
    void stepBodies(Context& ctx, float dt);
    void stepBumps(Context& ctx);
    void wakeTemper(Pedestrian& p, Context& ctx, bool hitHard);
    glm::vec3 playerChest(Context& ctx) const;
    void armFighter(Fighter& f, Pedestrian& p, uint8_t weapon);
    void playerLosesWeapon(Context& ctx, Fighter& thief, Pedestrian& p, FightEvents& out);
    void playerDisarms(Context& ctx, Fighter& f, Pedestrian& p, FightEvents& out, bool sure = false);
    void stepPickups(Context& ctx, float dt, FightEvents& out);
    // Holds on Teo.
    struct Control {
        Hold hold = Hold::None;
        uint32_t by = 0;
        float t = 0.0f;          // seconds in this hold
        float position = 0.0f;   // -100 Teo's out .. +100 they finish it
        float next = 0.6f;       // seconds to their next knee, punch or squeeze
        float teoCd = 0.0f;      // seconds before Teo can throw another knee
        float choke = 0.0f;      // 0..1
        EnvTarget wall;          // Pinned: what he's pinned against
        float outFor = 0.0f;     // seconds left lying there after being choked or knocked out
        float last = -100.0f;    // when the last hold on him ended (no instant re-grab)
    };
    bool tryHoldPlayer(Fighter& f, Pedestrian& p, Context& ctx, Hold h);
    void stepControl(const FightInput& in, Context& ctx, float dt, FightEvents& out);
    void endHold(Context& ctx, bool escaped);
    EnvTarget findEnvironmentAt(const glm::vec3& head, const glm::vec3& chest, Context& ctx) const;
    float rnd();

    StyleId m_style = StyleId::Mma;
    Fighter m_me;
    Control m_ctl;
    GroundPos m_gpos = GroundPos::SideControl; // Teo on top (m_me.act == Ground)
    float m_gpass = 0.0f;
    float m_gnext = 1.0f;                       // seconds to the bottom person's next try
    uint32_t m_wantGround = 0;                  // (tests) startGround, done on the next step
    GroundPos m_wantGroundPos = GroundPos::SideControl;
    float m_wantHoldFor = 0.0f;                 // seconds a wanted hold waits for the person to stand
    uint32_t m_wantHold = 0; // (tests) startHold, done on the next step
    Hold m_wantHoldKind = Hold::None;
    std::vector<Fighter> m_npcs;
    std::unordered_map<uint32_t, FightBody> m_bodies; // 0 = Teo
    Stats m_stats;
    float m_lastFighting = -100.0f;  // when Teo last fought (his body resets a while after)
    std::vector<Brawl> m_brawls;
    std::vector<Pickup> m_pickups;
    std::vector<Bark> m_barks;
    std::string m_prompt;
    EnvTarget m_env;
    std::string m_lastCombo;
    float m_lastComboTime = -100.0f;
    int m_streak = 0;
    float m_lastLanded = -100.0f;
    float m_grabDown = -1.0f;     // seconds F has been held near someone (-1: not)
    uint32_t m_grabTarget = 0;
    float m_time = 0.0f;
    float m_nextAmbient = 90.0f;
    int m_nextBrawl = 1;
    uint32_t m_lastBumpBark = 0;
    bool m_wasDown = false;       // the player was on the ground last step
    uint64_t m_rng = 0x9E3779B97F4A7C15ull;
};

} // namespace sandbox::fight
