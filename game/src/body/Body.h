#pragma once
// The player's body: what they eat, how they sleep, what they're hooked on,
// how fit they are, what's broken, and how they feel about all of it.
//
//   Cores (0..100): health, stamina and focus. They drain over game time and
//   are filled by eating and sleeping. The bars on top of them (health in
//   Simulation, stamina and focus here) refill faster the fuller the core.
//   Substances: nicotine, alcohol, Rush (an upper), Haze (a downer) and
//   painkillers. Each has a level in the blood that wears off, and a
//   dependence that builds with use. Go without once hooked and withdrawal
//   sets in (shakes, cravings, blurry aim) until dependence fades; patches,
//   support meetings and rehab help.
//   Weight and fitness: calories in and out, workouts and running. They set
//   top speed and how much stamina you have.
//   Sickness: colds, food poisoning from shady street food, hangovers.
//   Stress: crime, lost sleep and withdrawal raise it; music, therapy, pets,
//   sleep (and, for a while, smoking and drinking) lower it.
//   Grooming: hair and beard grow; haircuts, shaves, tattoos; scars stay.
//   Injuries: bleeding, broken bones, bruising, concussion. They heal slowly
//   on their own, or quickly at a hospital or a back-alley doc.
//   Vial No. 9: an experimental drug from the back alleys that either heals
//   everything, boosts everything, or makes it all worse.
//
// Age is only a character-creator slider (CharacterProfile): it isn't simulated.
//
// Pure simulation: no physics, no drawing. Simulation steps it and turns
// effects() into movement, aim and health; BodyView turns them into the
// HUD and the screen effects. Time: game hours (kSecondsPerGameHour real
// seconds each), so a game day passes in 48 real minutes.

#include "body/Consumables.h"
#include "body/Jewels.h"
#include "body/Style.h"
#include "body/Workouts.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::body {

constexpr float kSecondsPerGameHour = 120.0f;

enum class Core : int { Health, Stamina, Focus, Count };

enum class SicknessKind : int { Cold, FoodPoisoning, Hangover, Infection, Count };
constexpr int kSicknessCount = int(SicknessKind::Count);
const char* sicknessName(SicknessKind k);

enum class InjuryKind : int { Bruising, Bleeding, BrokenArm, BrokenLeg, BrokenRibs, Concussion, Count };
const char* injuryName(InjuryKind k);

// Where something is on the body (scars, tattoos).
// (LeftArm / RightArm are the upper arms, LeftLeg / RightLeg the shins; the
// rest were added for the tattoo parlours and come after, so old saves keep.)
enum class BodySpot : int {
    Face, Neck, Chest, Back, LeftArm, RightArm, LeftHand, RightHand, LeftLeg, RightLeg,
    LeftForearm, RightForearm, Stomach, Ribs, Throat, BehindEar, LeftKnuckles, RightKnuckles, LeftThigh, RightThigh,
    Count
};
const char* bodySpotName(BodySpot s);

struct Injury {
    InjuryKind kind = InjuryKind::Bruising;
    float severity = 0.5f;  // 0..1
    float healed = 0.0f;    // 0..1: gone at 1
    bool treated = false;   // bandaged / in a cast / stitched: heals faster, bleeding stops
    bool left = false;      // which arm or leg
    BodySpot spot = BodySpot::Chest; // where it shows (a bruise on the face is a black eye)
    float ageHours = 0.0f;  // game hours since it happened (a bruise's colour goes by it)
};

// A bruise's colour as it heals (real bruises: red at once, blue-purple for
// the first days, green near day six, yellow-brown after a week, gone in two
// to three). Game days are 48 real minutes, so the stages are kept in game days.
enum class BruiseStage : int { Fresh, Purple, Green, Yellow, Count };
BruiseStage bruiseStage(const Injury& i);
const char* bruiseStageName(BruiseStage s);

// A break that healed badly (never set in a cast or a sling): it aches in the
// cold and wet and slows him until a surgeon fixes it.
struct OldInjury {
    InjuryKind kind = InjuryKind::BrokenLeg; // BrokenArm, BrokenLeg or BrokenRibs
    bool left = false;
    float severity = 0.5f; // 0..1: how badly it set
    int day = 0;           // game day it healed wrong
};

enum class ScarKind : int { Bullet, Cut, Surgery, RoadRash, Claws };
struct Scar {
    BodySpot spot = BodySpot::Chest;
    ScarKind kind = ScarKind::Cut;
    int day = 0; // game day it happened
};
struct Tattoo {
    BodySpot spot = BodySpot::RightArm;
    int design = 0;        // index into tattooDesigns() / tattooTable() (body/Ink.h)
    int size = 1;          // InkSize: 0 small, 1 medium, 2 large
    float tilt = 0.0f;     // degrees, + = turned clockwise as you look at it
    float ageHours = 1e6f; // game hours since the needle (fresh under kInkHealHours)
    bool fresh() const { return ageHours < 72.0f; }
};

// What a barber or tattoo artist can do (names, for menus and the save file).
const std::vector<const char*>& hairStyles();  // "Buzz cut", "Crew cut"...
const std::vector<const char*>& beardStyles(); // "Clean shaven", "Stubble"...
const std::vector<const char*>& tattooDesigns();

// Where a bullet or blow lands on the player.
enum class HitZone : int { Head, Torso, Arm, Leg, Count };

// How much tougher Teo (the main character) is than everyone else. NPCs use
// the realistic wound model in damage/Wounds.h, where a headshot kills and a
// femoral hit bleeds out in half a minute; Teo uses these multipliers so the
// game stays playable. 1 everywhere = as fragile as anyone.
struct Resilience {
    // Health lost per hit, times the shooter's damage, by where it lands.
    float zoneDamage[int(HitZone::Count)] = {1.5f, 1.0f, 0.55f, 0.65f};
    // No one-shot kills: one hit never takes more than this much health
    // (a headshot from full health leaves him hurt and dazed, not dead).
    float maxSingleHit = 45.0f;
    float injuryChance = 0.45f;   // odds of broken bones and concussions, times the normal odds
    float injurySeverity = 0.65f; // how bad an injury is, times normal
    float bleedRate = 0.5f;       // health lost to bleeding, times normal
    float intoxication = 0.6f;    // how drunk a drink gets him (not how addictive it is; drugs hit as hard as anyone)
    // Health lost for a hit of `raw` damage in `zone`.
    float hitDamage(HitZone zone, float raw) const;
};

// Hair, beard, ink, scars and how clean he is.
struct Grooming {
    Grooming();
    // Lengths by region (body/Style.h): hair in cm (about 0.6 cm a game day),
    // beard in mm (about 2.5 mm a game day).
    std::array<float, kHairRegions> hair{};
    std::array<float, kBeardRegions> beard{};
    int hairStyle = 0;  // hairStyleTable(): what it was last cut as
    int beardStyle = 0; // beardStyleTable()
    int dye = 0;             // hairDyeTable(): 0 his own colour
    float dyeGrownCm = 0.0f; // his own colour grown in at the roots since it was dyed
    float topCm() const { return std::max(hair[size_t(HairRegion::Top)], hair[size_t(HairRegion::Crown)]); }
    float beardMm() const;  // the longest region
    std::vector<Tattoo> tattoos;
    std::vector<Scar> scars; // they stay
    std::vector<Jewel> jewels; // piercings in, jewelry on (body/Jewels.h; one per slot)
    std::vector<Jewel> stowed; // jewelry he owns but isn't wearing (taken off, or swapped out): free to put back on
    // Clean or not. Sweat from running, fights and heat; grime from the street,
    // falls and fights; both wash off in a shower (swimming takes some).
    float sweat = 0.0f;          // 0..1
    float grime = 0.0f;          // 0..1
    float hoursSinceWash = 6.0f; // game hours: oily hair and a smell build up
    float product = 0.0f;        // game hours of gel or pomade left (the wet look)
};

// Chosen in the character creator (later): not simulated.
struct CharacterProfile {
    float age = 28.0f; // 18..80, a slider only
};

// What the player is doing this step (filled in by Simulation).
struct Activity {
    float speed = 0.0f;       // m/s across the ground (on foot)
    bool sprinting = false;   // holding sprint and moving
    bool aiming = false;      // a weapon raised
    bool inCar = false;
    bool firedShot = false;   // pulled the trigger this step
    int wantedStars = 0;
    bool ragdoll = false;     // knocked down
    float temperature = 15.0f;// C, the air where he is
    bool wet = false;         // out in the rain or snow
    bool sheltered = false;   // indoors or under cover
    bool swimming = false;    // in the water, swimming
    bool cycling = false;     // pedalling a bike
    int blowsLanded = 0;      // fight hits that landed this step (strength training)
};

// How the body changes the game right now.
struct Effects {
    // Movement
    float moveSpeed = 1.0f;   // times normal
    bool canSprint = true;
    bool canJump = true;
    float limp = 0.0f;        // 0..1 (the leg that hurts: limpLeft)
    bool limpLeft = false;
    float stagger = 0.0f;     // 0..1: drunk weaving
    bool frozen = false;      // retching / coughing fit: can't move for a moment
    // Aim
    float swayDegrees = 0.0f; // the crosshair drifts this much
    float shake = 0.0f;       // fast tremor (withdrawal, fear), degrees
    float extraSpread = 0.0f; // degrees added to the weapon's spread
    // Health
    float healthRegen = 1.0f; // times normal
    float staminaMax = 100.0f;
    // Screen (0..1 each)
    float blur = 0.0f, doubleVision = 0.0f, wobble = 0.0f, vignette = 0.0f, desaturate = 0.0f, hueShift = 0.0f;
    glm::vec3 tint{1.0f};     // multiplies the colour
    float tintAmount = 0.0f;
    float pulse = 0.0f;       // heartbeat throb at the edges (bleeding, panic)
    float blackout = 0.0f;    // fade to black (asleep, passing out)
};

// A status line for the HUD ("Drunk", "Broken leg", "Craving nicotine").
struct Status {
    std::string text;
    int severity = 0; // 0 good / neutral, 1 mild, 2 bad, 3 serious
};

class Body {
public:
    explicit Body(uint64_t seed = 0x5EED);

    // One fixed step (real seconds).
    void step(const Activity& a, float dt);

    // --- Things that happen to you ---
    // Eat, drink, smoke, take something or get a service. Returns what the
    // HUD should say (empty: nothing happened). Pocket items go in your
    // pocket instead (see usePocket).
    std::string use(ItemId id, int option = 0);
    // Buys a pocket item: adds it to the pocket.
    void stock(ItemId id, int count);
    int pocketCount(ItemId id) const { return m_pocket[size_t(int(id))]; }
    std::string usePocket(ItemId id);
    std::vector<ItemId> pocketItems() const; // what you're carrying

    // Sleep for this many game hours (a bed at home). Returns the HUD line.
    std::string sleep(float hours);
    // Hurt by something: picks injuries and maybe a scar.
    // `zone`: where it landed (gunshots and blows; picks the injury).
    enum class Cause { Gunshot, Fall, Crash, Melee, Animal };
    void hurt(Cause cause, float amount, HitZone zone = HitZone::Torso);
    // Teo's toughness (see Resilience). Body is only ever the player's.
    Resilience resilience;
    // Tattoo shop: takes the tattoo off this spot at once (true if there was one).
    bool removeTattoo(BodySpot spot);
    // Treatment: true for the hospital, false for the back-alley doc.
    std::string treat(bool hospital);
    // What treatment costs right now (dollars).
    int treatmentCost(bool hospital) const;
    // Passes game time (an hour at the gym, three days in rehab).
    void passTime(float hours, bool asleep);

    // --- What the body is like ---
    float core(Core c) const { return m_core[size_t(int(c))]; }
    float stamina() const { return m_stamina; }
    float focus() const { return m_focus; }
    float stress() const { return m_stress; }
    float weightKg() const { return m_weight; }
    float fitness() const { return m_fitness; } // 0..1
    float level(Substance s) const { return m_sub[size_t(int(s))].level; }
    float dependence(Substance s) const { return m_sub[size_t(int(s))].dependence; }
    float withdrawal(Substance s) const;
    float sickness(SicknessKind k) const { return m_sick[size_t(int(k))]; }
    const std::vector<Injury>& injuries() const { return m_injuries; }
    bool has(InjuryKind k) const;
    const Grooming& grooming() const { return m_groom; }
    Grooming& grooming() { return m_groom; }
    CharacterProfile profile;
    float hoursAwake() const { return m_awake; }
    double clock() const { return m_clock; } // game hours since the start (day 1, 8 AM = 8)
    void setClock(double hours) { m_clock = hours; } // tests and the dev menu: jump to a day and time
    int day() const { return int(m_clock / 24.0) + 1; }
    std::string clockText() const;          // "Day 2, 14:20"
    // Body shape for the character meshes (later): 0..1 each.
    float bodyFat() const;
    // Lean muscle (0..1), built by strength training and fights, lost slowly
    // without them; fitness() is cardio (running, swimming).
    float muscle() const { return m_muscle; }
    // Words for his build as a witness would put it: "slim build", "muscular build", "heavyset"...
    std::string buildWords() const;
    // How unwashed he is: 0 fresh from the shower .. 1 people step away.
    float smell() const;
    // Run down: no sleep, binges, long chases, sickness (dark circles, pale, red eyes). 0..1.
    float haggard() const;
    // Breaks that healed wrong; and how much they hurt right now (0..1, cold and wet make it worse).
    const std::vector<OldInjury>& oldInjuries() const { return m_old; }
    float oldInjuryAche() const { return m_ache; }
    // "Fortified" by Vial No. 9: game hours left.
    float boostedHours() const { return m_boosted; }

    Effects effects() const;
    std::vector<Status> statuses() const;
    const char* mood() const; // "Calm", "Uneasy", "Stressed", "Panicking"

    // Health change the body wants this step (bleeding, starving, overdose),
    // for Simulation to apply. Negative hurts.
    float takeHealthChange();
    // The body gave out (overdose, alcohol poisoning): a reason, once.
    std::string takeCollapse();
    // Showered since the last call (main.cpp washes the blood and dirt off his mesh).
    bool takeWashed() { return std::exchange(m_washed, false); }
    // Things to tell the player ("You feel sick...").
    std::vector<std::string> takeMessages();
    // Cardio and strength training (body/Workouts.h); its notes are the HUD's workout toasts.
    Workouts& workouts() { return m_workouts; }
    const Workouts& workouts() const { return m_workouts; }

    // --- Saving ---
    void save(std::ostream& out) const;          // "body ..." lines
    bool loadLine(const std::string& line);       // one "body ..." line; false if not ours
    // Dev menu / test hooks: "drunk 6", "break leg", "bleed", "sick food",
    // "stress 80", "vial heal|boost|worse", "cores 100 20 50", "weight 110",
    // "fitness 0.9", "beard 30", "hooked nicotine", "time 12", "heal", "reset",
    // "muscle 0.9", "unwashed 96", "shower", "oldbreak leg|arm|ribs", "nosleep 30", "blackeye".
    // Returns false for a command it doesn't know.
    bool devCommand(const std::string& command);
    // Every dev command, for a menu.
    static const std::vector<const char*>& devCommandList();

    // Dev menu cheats. Simulation calls applyCheats() after each step.
    struct Cheats {
        bool infiniteStamina = false; // stamina and focus bars always full, never winded
        bool noInjuries = false;      // hurt() does nothing; existing injuries and bleeding cleared
        bool noSubstances = false;    // no highs, addiction, withdrawal or sickness
        bool maxCores = false;        // health, stamina and focus cores held at 100
    } cheats;
    void applyCheats();

    // Experimental: 0 heal, 1 boost, 2 worse (-1: random).
    std::string vial(int outcome = -1);

private:
    struct SubstanceState {
        float level = 0.0f;       // in the blood
        float dependence = 0.0f;  // 0..1
        float clean = 0.0f;       // game hours since the level dropped below a craving's worth
        float peak = 0.0f;        // highest level this binge (hangovers)
        float nextCraving = 2.0f; // game hours until the next craving message
    };
    void gameHours(const Activity& a, float h, bool asleep);
    void applyTraining(); // the workouts' fitness gains and losses
    void addInjury(InjuryKind k, float severity, bool left, BodySpot spot = BodySpot::Count);
    void addScar(BodySpot spot, ScarKind kind);
    void say(const std::string& s);
    float random();
    float injuryAmount(InjuryKind k) const; // worst untreated severity left
    void clampAll();

    void stepHygiene(const Activity& a, float h, bool asleep);
    void stepOldInjuries(const Activity& a, float h);
    std::array<float, 3> m_core{80.0f, 80.0f, 80.0f};
    float m_stamina = 100.0f, m_focus = 100.0f;
    bool m_winded = false;    // ran the stamina bar dry: no sprint until it's back to 25
    float m_stress = 15.0f;
    float m_weight = 80.0f, m_fitness = 0.35f;
    float m_muscle = 0.45f;        // Teo starts lean and athletic
    float m_trained = 0.3f;        // training history 0..1: muscle memory (what's lost comes back faster, and less is lost)
    float m_sleepDebt = 0.0f;      // game hours of sleep owed (haggard)
    float m_binge = 0.0f;          // 0..1: how hard he's been partying lately
    float m_ache = 0.0f;           // old injuries aching now
    float m_nextAche = 2.0f;       // game hours until it's mentioned again
    std::vector<OldInjury> m_old;
    bool m_washed = false;
    float m_exercisedToday = 0.0f; // game hours since the last real exercise
    float m_kcal = 0.0f;           // eaten but not yet burned or stored
    std::array<SubstanceState, kSubstanceCount> m_sub{};
    std::array<float, kSicknessCount> m_sick{};
    float m_coldMeds = 0.0f;  // game hours of relief left
    float m_patch = 0.0f;     // nicotine patch: game hours left
    float m_support = 0.0f;   // after a meeting: game hours of help left
    float m_music = 0.0f;     // after a song or three: game hours of calm
    float m_boosted = 0.0f;   // Vial No. 9's good side: game hours left
    float m_retch = 0.0f;     // seconds left of a retching fit
    float m_nextRetch = 1.0f; // game hours until the next one (food poisoning)
    float m_nextSneeze = 1.0f;
    float m_hueTime = 0.0f;   // Vial No. 9's bad side: seconds of strange colours left
    float m_passedOut = 0.0f; // seconds left out cold
    std::vector<Injury> m_injuries;
    std::array<int, kItemCount> m_pocket{};
    Grooming m_groom;
    double m_clock = 8.0;
    float m_awake = 2.0f;
    float m_lastShotStress = -100.0f; // real seconds (stress from shooting, once per few seconds)
    float m_realTime = 0.0f;
    int m_lastStars = 0;
    float m_healthChange = 0.0f;
    std::string m_collapse;
    std::vector<std::string> m_messages;
    Workouts m_workouts;
    uint64_t m_rng;
};

} // namespace sandbox::body
