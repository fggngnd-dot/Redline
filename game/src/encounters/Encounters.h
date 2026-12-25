#pragma once
// Random street events: the things that happen near Teo that nobody planned.
// A purse snatched off a woman's shoulder, a mugging in a side street, a
// carjacking at a red light, someone collapsing on the sidewalk, a driver
// stranded beside a dead car, a cop chasing a runner past him.
//
//   * The director picks what happens, every couple of seconds, from a
//     weighted table: the kind of district, the hour, the rain, whether Teo
//     is on foot or driving, armed, wanted or on a mission. One event at a
//     time, a quiet gap after each, a cooldown per kind, never the same kind
//     twice running, nothing in the first minute after loading.
//   * Events are staged with the city's own people: the victim is usually
//     someone already walking down that sidewalk, 35 to 110 m away; the
//     culprits walk in from round them. Nothing pops in front of the camera.
//   * Teo notices by ear first (a scream, "Stop him!"), then by people
//     turning, and a light-blue dot on the minimap while it's live. No icons
//     over anyone's head (vvslov's rule).
//   * Every event can be helped, ignored or turned to Teo's own advantage.
//     Helping pays in thanks, sometimes cash; exploiting pays in cash and
//     heat (the victim calls it in, with Teo's description).
//   * Lines are text with a voice slot each (EncounterLines.h): subtitles
//     until a real recording of that slot exists. No AI voices.
//
// Stepped by Simulation (EncounterSim.cpp); EncounterView draws the loot,
// subtitles and prompts; EncounterAudio plays the screams and the recorded
// lines. Plan: "Redline random events, strangers and legends"
// (https://claude.ai/artifact/5V9WsVJNUhoM3Wmgcuc7h1).

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
struct Car;
struct Pedestrian;
struct TrafficAgent;
} // namespace sandbox

namespace sandbox::encounters {

enum class Kind : uint8_t {
    PurseSnatch, // a thief grabs a bag and runs
    Mugging,     // a knife in a side street after dark
    Carjack,     // a driver dragged out at a red light
    Collapse,    // someone drops on the sidewalk
    Breakdown,   // a dead car and a driver who needs a lift
    FootChase,   // an officer chasing a runner past Teo
    Shoplifter,  // a runner out of a shop door, arms full, the clerk shouting
    DrunkRide,   // a drunk at closing time who needs a ride home
    LostTourist, // a tourist who can't find the landmark they came for
    CarFire,     // a crashed car burning with the driver still in it
    Valet,       // a busy valet hands Teo someone else's keys
    Count
};
constexpr int kKinds = int(Kind::Count);

enum class Outcome : uint8_t {
    None,
    Helped,    // Teo stepped in (and it worked)
    Exploited, // Teo took advantage: kept the bag, robbed the victim, took the car, let the runner go by tripping the cop
    Ignored,   // Teo was there and walked on
    Missed,    // it happened out of his sight and ended (counts for nothing)
    Count
};

struct KindInfo {
    const char* id;       // "purse_snatch": flags, the dev menu, --encounter
    const char* name;     // "Purse snatch"
    float cooldown;       // real seconds before this kind can happen again
    float timeout;        // seconds it can run before it ends by itself
};
const KindInfo& kindInfo(Kind k);
const char* outcomeName(Outcome o);
// By id ("purse_snatch") or name, case ignored; Kind::Count if none.
Kind kindFromName(const std::string& name);

// How likely an event of this kind is at a place and hour, 0..1 (0 = never).
// `district` is a PopDistrict, `rain` mm/h.
float kindWeight(Kind k, int district, float hour, float rain, bool driving);

// Something dropped or taken: a handbag, a wallet, a phone. On the ground
// (held == false) or in Teo's hands.
struct Loot {
    enum class Item : uint8_t { Handbag, Wallet, Phone, Goods, Camera } item = Item::Handbag;
    uint32_t encounter = 0;
    glm::vec3 position{0.0f};
    float yaw = 0.0f;
    int cash = 0;         // what's inside
    bool held = false;    // Teo has it
    bool gone = false;    // handed back or emptied
};
const char* lootName(Loot::Item item); // "handbag"

// A line said out loud: a subtitle, and the voice slot a recording of it would have.
struct Spoken {
    uint32_t who = 0;      // pedestrian id (0: nobody in particular)
    std::string name;      // the subtitle's speaker: "Woman", "Officer", "Thief"
    std::string text;
    std::string slot;      // "enc.purse_snatch.victim_shout.02"
    glm::vec3 position{0.0f};
    float time = 0.0f;
    bool female = false;   // whose voice it would be
    bool shout = false;    // raised voice (carries further)
};

// Sounds the system wants played (EncounterAudio): all real recordings.
struct Cue {
    enum class Kind : uint8_t { Scream, Gasp, Thud, Grab, Panic } kind = Kind::Scream;
    glm::vec3 position{0.0f};
    float strength = 1.0f;
    bool female = true;
};

// For the game: money in and out of the wallet, a notice, and what happened
// (the city's memory, the news and the case files can take it from here).
struct EncounterEvent {
    Kind kind = Kind::PurseSnatch;
    Outcome outcome = Outcome::None;
    int cash = 0;          // into (+) or out of (-) the wallet
    std::string text;      // the notice ("Bag returned")
    glm::vec3 position{0.0f};
    uint32_t victim = 0;   // pedestrian id of the person it happened to
    uint32_t incident = 0; // the police incident Teo's part became, if any
};

struct Encounter {
    uint32_t id = 0;
    Kind kind = Kind::PurseSnatch;
    int variant = 0;
    int phase = 0;          // each kind's own steps (Encounters.cpp)
    float t = 0.0f;         // seconds in this phase
    float age = 0.0f;       // seconds since it started
    glm::vec3 at{0.0f};     // where it's happening (follows the action)
    uint32_t victim = 0;    // pedestrian ids (0: none)
    uint32_t culprit = 0;
    uint32_t helper = 0;    // a bystander, the officer
    bool victimWasWalker = false; // borrowed from the street: handed back to it after
    uint32_t car = 0;       // Car::id (carjack, breakdown)
    uint32_t agent = 0;     // TrafficAgent::id (carjack)
    uint32_t loot = 0;      // index + 1 into loot()
    glm::vec2 goal{0.0f};   // where someone is headed (a gas station, the jacker's getaway)
    bool route = false;     // the map routes Teo to `goal` (a ride, a walk he's leading)
    float reach = 0.0f;     // how close to `goal` counts as there (a landmark's size)
    float apart = 0.0f;     // seconds Teo has been too far from the person following him
    uint32_t incident = 0;
    bool teoInvolved = false; // Teo did something (stepped in, came close, took something)
    bool teoNear = false;     // within earshot at some point
    bool teoClose = false;    // within 25 m now
    float held = 0.0f;        // seconds E has been held for its dark option
    float sinceSeen = 0.0f;   // seconds Teo has been far away
    Outcome outcome = Outcome::None;
    bool ending = false;
    float endIn = 0.0f;       // seconds after the outcome until its people go back to the street
};

// What the system needs from Teo this step (Simulation fills it, EncounterSim.cpp).
struct EncounterInput {
    glm::vec3 feet{0.0f};      // or the car's position while driving
    float yaw = 0.0f;
    bool onFoot = false;
    bool driving = false;
    float carSpeed = 0.0f;     // m/s
    const Car* car = nullptr;  // the one he's in
    bool down = false;         // knocked down, wasted, busted
    bool act = false;          // E pressed this step
    bool actHeld = false;      // E held
    bool aiming = false;       // a weapon raised
    int stars = 0;
    float hour = 12.0f;
    float rain = 0.0f;
    bool paused = false;       // a mission, a cutscene: the director starts nothing (what's live goes on)
    glm::vec2 cameraForward{0.0f, -1.0f};
};

class EncounterSystem {
public:
    EncounterSystem();

    bool enabled = true;      // the director picks new events (dev menu, REDLINE_NO_ENCOUNTERS=1, --no-encounters)
    float gap = 90.0f;        // real seconds of quiet after one ends before the next can start
    float settle = 60.0f;     // ... and after loading
    float rate = 1.0f / 140.0f; // chance per second, when something could happen, that it does

    // Once per simulation step.
    void step(Simulation& sim, const EncounterInput& raw, float dt, float now);
    // Drops everything (a new world, a load, the dev menu's reset): the people go back to the street.
    void clear(Simulation* sim);

    // Dev menu, --encounter and the checks: start one near Teo now (whatever the hour), its id or 0.
    uint32_t start(Simulation& sim, Kind kind, const EncounterInput& in, float now, uint64_t seed = 0);
    // The dev menu's "skip the wait": no gap, no cooldowns.
    void resetCooldowns();
    // A new game (the save registry's reset): how they've gone so far forgotten.
    void clearTally() { m_tally = Tally{}; }

    const std::vector<Encounter>& live() const { return m_live; }
    Encounter* find(uint32_t id);
    const std::vector<Loot>& loot() const { return m_loot; }
    // What E does right now (empty: E isn't ours), and the held option beside it.
    const std::string& prompt() const { return m_prompt; }
    const std::string& holdPrompt() const { return m_holdPrompt; }
    float holdProgress() const { return m_holdProgress; } // 0..1 while E is held for the dark option
    bool takesKeys() const { return !m_prompt.empty() || !m_holdPrompt.empty(); }
    // Teo is carrying something that isn't his ("a woman's handbag"), or empty.
    std::string carrying() const;

    std::vector<EncounterEvent> takeEvents() { std::vector<EncounterEvent> o; o.swap(m_events); return o; }
    std::vector<Spoken> takeLines() { std::vector<Spoken> o; o.swap(m_lines); return o; }
    std::vector<Cue> takeCues() { std::vector<Cue> o; o.swap(m_cues); return o; }

    // How it's gone so far (the save file, the dev menu's list, the checks).
    struct Tally {
        std::array<std::array<int, int(Outcome::Count)>, kKinds> outcomes{};
        int started = 0;
        int goodwill = 0;   // + helped, - exploited (shown nowhere yet: the city's memory takes over once it's in)
    };
    const Tally& tally() const { return m_tally; }
    float cooldownLeft(Kind k, float now) const;
    float quietLeft(float now) const;

    // Save lines ("encounters ..."), and reading one back (false: not ours).
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

    // Checks: force the next pick (Kind::Count: no forcing), make the culprit flee/fight on a coin flip.
    Kind forceKind = Kind::Count;

private:
    bool startPurseSnatch(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startMugging(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startCarjack(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startCollapse(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startBreakdown(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startFootChase(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    // (EncountersMore.cpp)
    bool startShoplifter(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startDrunkRide(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startLostTourist(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startCarFire(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    bool startValet(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed);
    void stepDrunkRide(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepLostTourist(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepCarFire(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepValet(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    // A parked car 'minD'..'maxD' from Teo (ahead of the camera if it can): a breakdown, a fire, a valet's.
    Car* pickParkedCar(Simulation& sim, const EncounterInput& in, float minD, float maxD, uint64_t seed);

    void stepPurseSnatch(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepMugging(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepCarjack(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepCollapse(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepBreakdown(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    void stepFootChase(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);
    // The bag/wallet part shared by the snatch and the mugging: on the ground, picked up, handed back or kept.
    bool stepLoot(Simulation& sim, Encounter& e, const EncounterInput& in, float dt);

    void finish(Simulation& sim, Encounter& e, Outcome o, const std::string& notice, int cash = 0);
    void release(Simulation& sim, Encounter& e);
    void say(Simulation& sim, Encounter& e, uint32_t who, const char* role, const char* cue, bool shout = false);
    void cue(Cue::Kind kind, const glm::vec3& at, float strength, bool female);
    uint32_t teoCrime(Simulation& sim, Encounter& e, const glm::vec3& where, const std::string& what);
    Pedestrian* pickWalker(Simulation& sim, const EncounterInput& in, float minD, float maxD, uint64_t seed, bool wantFemale = false);
    void setPrompt(const std::string& tap, const std::string& hold);

    std::vector<Encounter> m_live;
    std::vector<Loot> m_loot;
    std::vector<EncounterEvent> m_events;
    std::vector<Spoken> m_lines;
    std::vector<Cue> m_cues;
    std::array<float, kKinds> m_lastEnded{};
    std::array<int, kKinds> m_lastVariant{};
    Kind m_lastKind = Kind::Count;
    float m_quietUntil = 0.0f;
    float m_nextLook = 0.0f;
    float m_now = 0.0f;
    bool m_started = false;   // the first step (the settle time counts from it)
    std::string m_prompt, m_holdPrompt;
    float m_holdProgress = 0.0f;
    bool m_wasHeld = false;   // E was down last step (a tap is on its release)
    bool m_holdUsed = false;  // this E press already did its tap or its hold
    uint32_t m_nextId = 1;
    uint64_t m_seed = 0xe7c0;
    Tally m_tally;
};

} // namespace sandbox::encounters
