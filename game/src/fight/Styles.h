#pragma once
// Hand-to-hand fighting: every strike, kick, knee, elbow and throw, and the
// martial arts that string them together.
//
// A style is a way of fighting: which moves come out when you press strike
// (L, the left mouse button) or kick (K) over and over, which named combos
// it knows (a press pattern like "LLK" that ends in a finisher), what it
// does running in, in the clinch and on the ground, and how good it is at
// blocking, taking weapons off people and choking them out.
//
// Pure data, no simulation: fight/FightSystem.h runs the fights.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::fight {

// Which part of the body a move uses (orthodox stance: the lead side is the left).
enum class Limb : uint8_t { LeadHand, RearHand, LeadFoot, RearFoot, LeadKnee, RearKnee, RearElbow, LeadElbow, Head, Weapon, Body };
// Where it lands.
enum class Target : uint8_t { Head, Body, Legs };

enum class MoveId : uint8_t {
    // Punches
    Jab, Cross, LeadHook, RearHook, LeadUppercut, RearUppercut, Overhand, BodyHook, ChainPunch, SpinningBackfist,
    SupermanPunch,
    // Elbows, knees, the head
    Elbow, SpinningElbow, ClinchKnee, FlyingKnee, Headbutt,
    // Kicks
    Teep, FrontKick, LowKick, BodyKick, HeadKick, SpinningBackKick, AxeKick, TornadoKick, GroinKick, FootSweep, MeiaLua,
    // Pushing people around
    Shove,
    // Weapons in the hand
    BatSwing, BatBackhand, BatOverhead, KnifeSlash, KnifeStab, KnifeBackhand, PistolWhip,
    // Grappling: done to someone held (the clinch) or lying down
    HipThrow, DoubleLeg, Suplex, Trip, GroundPunch, Choke, Armbar,
    Count
};
constexpr int kMoveCount = int(MoveId::Count);

struct MoveInfo {
    const char* name;
    Limb limb;
    Target target;
    float windup;    // seconds before it lands
    float active;    // seconds it can land
    float recovery;  // seconds after, before the next move (a combo can cut in)
    float reach;     // metres from chest to chest it connects at
    float damage;    // to the player's health (100), before Teo's toughness
    float energy;    // to an NPC: blunt energy for damage/Wounds.h (a 9 mm round is 1)
    float push;      // N·s into the body it hits
    float stamina;   // of 100
    float lunge;     // metres the attacker steps in with it
    bool spin = false;      // the body turns all the way round (spinning attacks)
    bool jump = false;      // both feet leave the ground
    bool knockdown = false; // drops whoever it lands on clean (sweeps, throws, a flush head kick)
    bool blade = false;     // cuts (knives)
    bool grapple = false;   // needs someone held or lying down
};
const MoveInfo& moveInfo(MoveId id);

enum class StyleId : uint8_t {
    Street, Boxing, MuayThai, Kickboxing, KravMaga, Bjj, Wrestling, Judo, Taekwondo, Karate, WingChun, Capoeira, Sambo, Mma,
    Count
};
constexpr int kStyleCount = int(StyleId::Count);

// A named string of presses: "LLK" = strike, strike, kick. The last move is
// the finisher (harder, and its name pops up when it lands).
struct Combo {
    const char* name;
    const char* presses;
    std::vector<MoveId> moves; // one per press
};

struct StyleInfo {
    const char* name;
    const char* blurb;
    std::vector<Combo> combos;  // the first combo starting with "L" is the plain strike chain, "K" the kicks
    MoveId running;             // strike while sprinting in
    MoveId clinchStrike;        // strike while holding someone
    MoveId throwMove;           // kick while holding someone: their throw or takedown
    MoveId groundStrike;        // strike with someone pinned on the ground
    MoveId submission;          // kick with someone pinned: a choke or a lock (or more strikes)
    float speed = 1.0f;         // move times divided by this
    float power = 1.0f;         // punches
    float kickPower = 1.0f;     // kicks and knees
    float defence = 1.0f;       // blocking: how much a block soaks, how wide the parry window
    float grappling = 1.0f;     // throws, takedowns, chokes, escaping holds
    float disarm = 0.7f;        // chance to take a weapon off someone (Krav Maga is best at it)
    bool takesYouDown = false;  // a throw ends on top (mount): ground strikes and submissions follow
    // Counters (fight/FightSystem.h): what strike comes back after a parry or a slip, what comes
    // up out of a duck, and what a caught kick turns into.
    MoveId counter = MoveId::Cross;
    MoveId duckCounter = MoveId::LeadHook;
    MoveId catchCounter = MoveId::FootSweep; // kick with their leg caught: sweep the standing leg (or dump them)
    float sprawl = 1.0f;        // how well they stuff a takedown (wrestlers, BJJ, MMA best)
    float catchKicks = 0.6f;    // 0..1 how readily they catch a body kick
};
const StyleInfo& styleInfo(StyleId id);

// What a press does next in a style, given the presses so far this chain
// ("" for a fresh one). Returns the move; `finisher` is set when the presses
// complete a named combo (whose name goes in `comboName`). When no combo
// continues the chain it starts over from this press (and `presses` is
// reset to just it).
MoveId nextMove(StyleId style, std::string& presses, char press, bool& finisher, std::string& comboName);

} // namespace sandbox::fight
