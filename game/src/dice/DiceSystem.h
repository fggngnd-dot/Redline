#pragma once
// "Shooting craps on the curb": dice games on the corners and stoops of Shy
// Town, for the people who live there and for Teo.
//
//   * Where and when: against a wall near a corner, or beside a stoop, mostly
//     in the neighbourhoods, from the afternoon until the small hours (late
//     only downtown), and never in the rain (DiceSites.cpp).
//   * A game: the shooter crouches facing the wall with money down, the
//     others squat round and fade it; the dice are thrown, bounce off the
//     wall and are read where they land (DicePhysics.h); the money changes
//     hands by the rules of street craps (Craps.h). Seven out and the dice go
//     round to the next player. Everyone has a name and a roll of cash.
//   * Teo can walk up, get in, cover the shooter, bet the side, shoot when
//     the dice come to him, and walk away. It's his real wallet.
//   * It goes wrong: a sore loser swings at whoever took the money, winners
//     get followed and jumped for it, the police rolling by or a shot
//     scatters everyone with money still on the ground, and now and then
//     somebody's dice are crooked.
//
// Pure simulation, stepped by Simulation (DiceSim.cpp); DiceView draws it and
// DiceAudio plays it.

#include "Pedestrians.h"
#include "Random.h"
#include "dice/Craps.h"
#include "dice/DicePhysics.h"
#include "dice/DicePose.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {
class EmergencyServices;
class TrafficSystem;
class World;
enum class PopDistrict : uint8_t;
namespace fight {
class FightSystem;
}
} // namespace sandbox

namespace sandbox::dice {

// A place a game can be held: a wall with clear, flat pavement in front.
struct Site {
    uint64_t key = 0;
    glm::vec3 wall{0.0f};   // on the pavement at the foot of the wall, the middle of the pit
    glm::vec2 out{0.0f, 1.0f}; // from the wall to the street
    float kerb = 3.4f;      // metres from the wall to the kerb
    bool stoop = false;     // stone steps beside the pit (drawn and solid whether or not there's a game)
    int district = 0;       // PopDistrict

    // Pit space (DicePhysics.h) to the world and back.
    glm::vec3 toWorld(const glm::vec3& p) const;
    glm::vec3 toPit(const glm::vec3& w) const;
    glm::quat rotation() const;
    float yawToward(const glm::vec3& from, const glm::vec3& to) const; // both in pit space; a world yaw
};
// The stoop's steps in pit space.
std::vector<Pit::Box> stoopBoxes();

// How likely a game is at this kind of place at this hour (0 = never).
float gameChance(int district, float hour);

struct DiceInput {
    glm::vec3 feet{0.0f};
    float yaw = 0.0f;
    bool onFoot = false;       // up and about, not in a car
    bool down = false;         // knocked down or out cold
    float health = 100.0f;     // Teo's
    bool act = false;          // E pressed
    bool leave = false;        // F pressed
    bool fireHeld = false;     // shaking the dice
    glm::vec2 stick{0.0f};     // movement keys: left/right the amount, up/down the choice
    int cash = 0;              // the wallet
    int stars = 0;             // wanted level
    float hour = 12.0f;
    float rain = 0.0f;         // mm/h
};

struct DiceContext {
    const World& world;
    PedestrianSystem& peds;
    fight::FightSystem& fights;
    const EmergencyServices& services;
    const TrafficSystem& traffic;
    redline::physics::PhysicsWorld& physics;
    bool people = true;
};

// For the game: money in and out of the wallet, and things worth a notice.
struct DiceEvent {
    int cash = 0;
    std::string text;
};
// For the sound.
struct DiceCue {
    enum class Kind : uint8_t { Ground, Wall, Die, Shoe, Shake, Grab, Bills } kind = Kind::Ground;
    glm::vec3 position{0.0f};
    float strength = 1.0f; // 0..1
};
struct DiceBark {
    uint32_t who = 0;   // pedestrian id (0: Teo)
    std::string name, line;
    float time = 0.0f;
};
// Money lying on the pavement for whoever picks it up.
struct LooseCash {
    glm::vec3 position{0.0f};
    int amount = 0;
    float age = 0.0f;
};

struct Seat {
    int id = 0;             // who this is to the Pot
    uint32_t ped = 0;       // 0: the player
    bool player = false;
    bool watcher = false;   // only here for the show
    int spot = 0;           // where round the pit (spot 0 shoots)
    int cash = 0, startCash = 0;
    std::string name;
    bool cheat = false;     // has a crooked pair in his pocket
    float coverAt = 0.0f;   // Cover: when they make up their mind
    bool decided = false;
    DiceStance stance;
    float cheerFor = 0.0f, groanFor = 0.0f, reachFor = 0.0f;
    float runIn = -1.0f;    // breaking up: seconds until they're off
    float sinceRattle = 1.0f;
    glm::vec3 via{0.0f};    // trading places: pass each other on the right (pit space)...
    float viaFor = 0.0f;    // ...for at most this many more seconds
};

struct Game {
    enum class Phase : uint8_t {
        Gather, // finding their places
        Stake,  // the shooter puts money down
        Cover,  // the others fade it
        Sides,  // on a point: bets on the side between rolls
        Shake,  // the dice rattling in the shooter's fist
        Roll,   // in the air and on the ground
        Read,   // everyone looks; the money moves
        Swap,   // seven out: the dice go round
        Over,   // broken up
    };
    uint32_t id = 0;
    Site site;
    Pit pit;
    Phase phase = Phase::Gather;
    float t = 0.0f;          // seconds into the phase
    float age = 0.0f, closing = 0.0f; // how old it is; when everyone calls it a night
    float copsGone = 1e9f;   // seconds since police were last in sight
    std::vector<Seat> seats; // in the order the dice go round
    int shooter = 0;         // index into seats
    Round round;
    Pot pot;
    DicePhysics dice;
    std::array<DieState, 2> previous, shown; // in pit space, this step and last (for smooth drawing)
    bool diceOut = false;    // on the ground (or in the air), not in somebody's hand
    std::array<int, 2> faces{0, 0}; // the last roll
    Call call = Call::NoRoll;
    ThrowResult::Why why = ThrowResult::Why::Good;
    std::string shout;       // what the roll was called
    std::vector<std::pair<int, Call>> history; // totals this shooter's turn
    int limit = 200;         // the most anyone puts down
    float shakeFor = 1.5f;   // how long the (NPC) shooter shakes them
    bool thrown = false, settled = false;
    bool crookedNow = false;   // the dice in play are loaded
    bool crookedUsed = false;  // ...or were, this shooter's turn
    int cheatedPlayer = 0;     // what the crooked dice have taken off the player
    bool asked = false;        // set up by the dev menu or --dice: any hour will do
    glm::vec3 stopFrom{0.0f};  // Over: what they're getting away from...
    bool stopHurry = false;    // ...at a run
    const Seat* byId(int who) const;
    Seat* byId(int who) { return const_cast<Seat*>(static_cast<const Game*>(this)->byId(who)); }
};

class DiceSystem {
public:
    DiceSystem();
    ~DiceSystem();

    void step(const DiceInput& in, DiceContext& ctx, float dt, float time);
    void clear(PedestrianSystem* peds, redline::physics::PhysicsWorld* physics);

    // --- The player ---
    bool playerIn() const { return m_playerGame != 0; }
    // Something here wants E (and F, once in the game) this step.
    bool takesKeys() const { return playerIn() || m_offer != 0 || (m_jump.stage == Jump::Stage::Demand); }
    // In a game: where to walk (world, length 0..1; zero = stay put), which way to face, how to crouch.
    glm::vec2 playerWalk() const { return m_walk; }
    float playerYaw() const { return m_playerYaw; }
    const DiceStance& playerStance() const { return m_stance; }
    const Game* playerGame() const;
    const Seat* playerSeat() const;
    // The choices on offer right now (up/down picks, left/right the amount, E does it).
    struct Choice {
        enum class Kind : uint8_t { PutDown, Pass, Fade, SitOut, Hits, Misses, Check, LoadedDice } kind = Kind::SitOut;
        std::string label;
        bool amount = false; // left/right changes it
    };
    const std::vector<Choice>& choices() const { return m_choices; }
    int choice() const { return m_choice; }
    int amount() const { return m_amount; }
    float power() const { return m_power; }         // shaking: how hard the throw would be (0..1), -1 not shaking
    bool myThrow() const;                           // the dice are in the player's hand
    const std::string& prompt() const { return m_prompt; }
    int playerNet() const { return m_net; }         // up or down this game
    bool hasLoadedDice() const { return m_ownLoaded; }
    bool usingLoadedDice() const { return m_useLoaded; }
    void giveLoadedDice() { m_ownLoaded = true; }

    // --- The world ---
    const std::vector<std::unique_ptr<Game>>& games() const { return m_games; }
    const std::vector<Site>& stoops() const { return m_stoops; } // near the player: for drawing
    const std::vector<LooseCash>& loose() const { return m_loose; }
    std::vector<DiceEvent> takeEvents() { std::vector<DiceEvent> o; o.swap(m_events); m_unsettled = 0; return o; }
    std::vector<DiceCue> takeCues() { std::vector<DiceCue> o; o.swap(m_cues); return o; }
    std::vector<DiceBark> takeBarks() { std::vector<DiceBark> o; o.swap(m_barks); return o; }
    // Someone following the player for their winnings.
    struct Jump {
        enum class Stage : uint8_t { None, Follow, Demand, Fight, Away } stage = Stage::None;
        std::vector<uint32_t> who;
        int amount = 0;      // what they're after; Away: what they got
        float t = 0.0f, downFor = 0.0f;
        uint32_t carrier = 0;
    };
    const Jump& jump() const { return m_jump; }

    // Dev menu, --dice and tests: a game at the nearest good spot now, whatever
    // the hour. Returns its id, 0 if there's nowhere.
    uint32_t startNear(DiceContext& ctx, const glm::vec3& near, float reach = 90.0f, int wantStoop = -1);
    // Makes the next decided hand end in a fight / the next walk-away end in a mugging / the dice crooked.
    float raidChance = 0.3f; // of a patrol in sight stopping; an officer on foot close by always ends it
    bool forceSore = false, forceJump = false, forceCrooked = false;
    bool scatter(); // dev menu, tests: somebody shouts "cops!"
    bool enabled = true;
    int maxGames = 2;
    // (Tests) starts the throws, talk and stakes from another seed: four sittings that are really four games.
    void reseed(uint64_t seed) { m_rng = Random{seed}; }

private:
    friend struct SiteFinder;
    void findStoops(DiceContext& ctx, const glm::vec3& near);
    void spawnGames(const DiceInput& in, DiceContext& ctx);
    uint32_t open(DiceContext& ctx, const Site& site, uint64_t seed, bool asked);
    void stepGame(Game& g, const DiceInput& in, DiceContext& ctx, float dt);
    void stepSeats(Game& g, const DiceInput& in, DiceContext& ctx, float dt);
    void enter(Game& g, Game::Phase p);
    void toss(Game& g, float power, float aim, std::array<int, 2> load);
    void readDice(Game& g);
    void settle(Game& g);
    void trouble(Game& g, const DiceInput& in, DiceContext& ctx);
    void nextShooter(Game& g);
    void moveTo(Seat& s, int spot);
    void askRound(Game& g);
    void npcBets(Game& g);
    void checkDice(Game& g, const DiceInput& in, DiceContext& ctx);
    enum class End { Quiet, Police, Panic, Fight };
    void breakUp(Game& g, End why, const glm::vec3& from, const std::vector<uint32_t>& spare = {});
    void stepBreakUp(Game& g, DiceContext& ctx, float dt);
    void callCops(Game& g);
    void sendOff(DiceContext& ctx, uint32_t ped);
    void removeSeat(Game& g, size_t index);
    void stepPlayer(const DiceInput& in, DiceContext& ctx, float dt);
    void offerChoices(Game& g, const DiceInput& in);
    void take(Game& g, const DiceInput& in, DiceContext& ctx);
    void joinGame(Game& g, const DiceInput& in);
    void leaveGame(DiceContext& ctx, const DiceInput& in, bool quietly);
    void startJump(Game& g, const DiceInput& in, DiceContext& ctx);
    void stepJump(const DiceInput& in, DiceContext& ctx, float dt);
    void stepLoose(const DiceInput& in, float dt);
    enum class Police { None, InSight, OnThem };
    Police policeNear(const Game& g, DiceContext& ctx, glm::vec3& where) const;
    void payPlayer(int amount, const std::string& text = "");
    int wallet(const DiceInput& in) const { return in.cash + m_unsettled; }
    void notice(const std::string& text) { m_events.push_back({0, text}); }
    void say(const Seat& s, const std::string& line, float delay = 0.0f);
    void sayAs(uint32_t who, const std::string& name, const std::string& line, float delay = 0.0f);
    void cue(DiceCue::Kind k, const glm::vec3& at, float strength = 1.0f);
    void drop(const glm::vec3& at, int amount);
    Game* game(uint32_t id);

    std::vector<std::unique_ptr<Game>> m_games;
    glm::vec3 m_playerAt{0.0f};
    std::vector<Site> m_stoops;
    std::unordered_map<uint64_t, std::vector<JPH::BodyID>> m_stoopBodies;
    std::unordered_map<uint64_t, float> m_quietUntil, m_bannedUntil; // by site key
    std::unordered_map<uint64_t, Site> m_checked;     // sites already measured (key 0: no good)
    std::vector<LooseCash> m_loose;
    std::vector<DiceEvent> m_events;
    std::vector<DiceCue> m_cues;
    std::vector<DiceBark> m_barks;
    Random m_rng{0xd1ce};
    uint32_t m_nextGame = 1;
    float m_time = 0.0f, m_nextLook = 0.0f;

    uint32_t m_playerGame = 0, m_offer = 0;
    int m_seatId = 0;
    glm::vec2 m_walk{0.0f};
    float m_walkFor = 0.0f, m_playerYaw = 0.0f;
    DiceStance m_stance;
    std::vector<Choice> m_choices;
    int m_choice = 0, m_amount = 20;
    float m_repeat = 0.0f;
    glm::vec2 m_stickWas{0.0f};
    float m_power = -1.0f, m_shakeT = 0.0f, m_throwPower = 0.6f;
    bool m_fireFresh = false;
    int m_unsettled = 0, m_net = 0, m_strikes = 0;
    bool m_ownLoaded = false, m_useLoaded = false;
    float m_joinedAt = 0.0f;
    std::string m_prompt;
    Jump m_jump;
};

} // namespace sandbox::dice
