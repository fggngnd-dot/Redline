#pragma once
// The manual of arms (gunplay G3): a round in the chamber, a magazine with
// its own count, spare magazines tracked one by one, reloads in stages that
// can be cut short, stoppages (Wikipedia: "Firearm malfunction") and the
// gun's condition, plus the ammunition loaded.
//
// Pure state and rules, no physics: Combat owns one GunState per cartridge
// gun (pistol, SMG, rifle, shotgun, deer rifle) and calls these as the
// trigger is pulled, the action cycles and the player reloads or clears it.
// The bow, the launcher and thrown explosives keep their simple count.
//
// Stoppages and how to clear them (the plan doc's table):
//   Dud (light strike)  click, no bang            tap-rack (fire again or R)
//   Hang fire           click, bang 0.1-0.5 s late  wait (it goes off by itself)
//   Stovepipe           case caught in the port   rack (fire again or R)
//   Failure to feed     slide home on nothing     tap-rack
//   Double feed         two rounds jammed         R: lock back, strip, rack, reload (~3 s)
//   Squib               weak pop, no recoil       R: rod the barrel (~6 s). A tap-rack
//                                                 clears the action but not the barrel:
//                                                 the next shot bulges it (gun ruined)
//   Runaway (full auto) keeps firing after the trigger is let go, till the magazine is dry

#include "Ballistics.h"
#include "GunRoster.h"
#include "Weapons.h"

#include <cstdint>
#include <vector>

namespace sandbox::combat {

// Is this a gun that fires cartridges (has a chamber, jams, takes ammo types)?
bool isCartridgeGun(WeaponId id);

bool isCartridgeGun(GunModel m);
// The model's action (ActionKind lives in GunRoster.h); a slot: its default model's.
ActionKind actionOf(GunModel m);
ActionKind actionOf(WeaponId id);
// Worked by hand between shots (pump, bolt, lever): the cycling sound and the tap-rack time.
inline bool cycledByHand(ActionKind a) { return a == ActionKind::Pump || a == ActionKind::Bolt || a == ActionKind::Lever; }

// --- Ammunition ----------------------------------------------------------

enum class AmmoKind : uint8_t {
    Standard,       // FMJ ball (handguns, the AK), 00 buckshot (shotgun), soft point (deer rifle)
    HollowPoint,    // expands: stays in people, bigger wound, less through walls
    ArmourPiercing, // hard core: through more, smaller wound
    Subsonic,       // slower, heavier: quieter, less reach, can short-cycle a semi-auto
    Slug,           // shotgun: one heavy lead slug
    Birdshot,       // shotgun: a cloud of tiny pellets: stings at range, cruel up close
    Count
};
struct AmmoInfo {
    const char* name;
    float massScale, speedScale, penScale, damageScale;
    int pellets;          // 0 = the weapon's own count
    int expands;          // -1 as the round is, 0 no, 1 yes
    float stoppageScale;  // more stoppages (subsonic short-cycles a semi-auto)
    float loudnessScale;
};
const AmmoInfo& ammoInfo(AmmoKind kind);
bool ammoFits(GunModel m, AmmoKind kind);
// The round fired, with the ammunition applied.
RoundSpec roundFor(GunModel m, AmmoKind kind);
int pelletsFor(GunModel m, AmmoKind kind);

// --- The gun's own state -------------------------------------------------

enum class Chamber : uint8_t { Empty, Live, Spent, Dud };
enum class Stoppage : uint8_t { None, Dud, HangFire, Stovepipe, FailureToFeed, DoubleFeed, Squib, Runaway, Count };
const char* stoppageName(Stoppage s);
// How the HUD says to clear it ("R: clear the double feed").
const char* clearHint(Stoppage s);

struct GunState {
    Chamber chamber = Chamber::Empty;
    int magazine = 0;           // rounds in the magazine in the gun (a tube for the shotgun); -1 = none in
    std::vector<int> pouch;     // spare magazines, rounds in each (magazine guns)
    int loose = 0;              // loose rounds (shell-by-shell guns)
    Stoppage stoppage = Stoppage::None;
    float hangFire = -1.0f;     // seconds until a hang fire goes off (< 0 none)
    bool lockedBack = false;    // slide or bolt held open on an empty magazine
    bool barrelBlocked = false; // a squib's bullet is stuck in the bore
    bool bulged = false;        // fired into a blocked bore: wrecked (wild spread)
    float condition = 0.0f;     // 0 clean .. 1 filthy (fouling, grit, rust)
    AmmoKind ammo = AmmoKind::Standard;
    int fired = 0;              // rounds through it
    int magExtra = 0;           // an extended magazine's extra rounds (Attachments.h)

    // Rounds ready to fire: the magazine plus a live round in the chamber (15+1).
    int inGun() const;
    int spare() const;
};

// A fresh gun with `rounds`: one chambered, the magazine filled, the rest in
// spare magazines (or loose shells). `limit`: most spare rounds carried.
void loadFresh(GunState& g, GunModel m, int rounds, int limit);
// Picked-up rounds: top up part-used spare magazines first, then new ones.
void addRounds(GunState& g, GunModel m, int rounds, int limit);

// What gets in the way of the gun working.
struct GunConditions {
    bool wet = false;       // rain, swum with it
    bool frozen = false;    // well below freezing
    bool limpWrist = false; // one-handed from a moving car, a broken arm
};
// Chance (0..1) one shot goes wrong.
float stoppageChance(GunModel m, const GunState& g, const GunConditions& c);
// Which stoppage, for a uniform random number u in [0,1).
Stoppage pickStoppage(GunModel m, float u);

// One pull of the trigger. Random numbers in [0,1): chance, kind, hang delay.
// `force`: make this shot go wrong this way (tests, --jam-at), None = roll.
struct TriggerResult {
    bool fired = false;    // a bullet leaves the muzzle (squibs don't)
    bool click = false;    // the hammer fell and nothing happened
    bool squib = false;    // a weak pop: the bullet lodged in the bore
    bool bulged = false;   // this shot went through a blocked bore
    bool cycled = false;   // the action worked by hand afterwards (pump, bolt): its sound
    bool lockedBack = false; // went empty and locked open
};
TriggerResult pullTrigger(GunState& g, GunModel m, const GunConditions& c, float uChance, float uKind, float uHang,
                          Stoppage force = Stoppage::None);
// A hang fire's delay ran out: the round goes off (and the action cycles).
void hangFireGoesOff(GunState& g, GunModel m);

// --- Reloading and clearing ---------------------------------------------

enum class ReloadKind : uint8_t {
    None,
    Tactical,   // rounds still in the gun: swap magazines, keep the chambered round (faster)
    Empty,      // locked back or no round chambered: magazine, then the slide release or a rack
    Shells,     // shell by shell into the tube or the bolt gun's magazine
    TapRack,    // dud, failure to feed, stovepipe, hang fire: slap the magazine, rack
    ClearJam,   // double feed: lock back, strip the magazine, rack twice, reload
    ClearBarrel // squib: rod the bullet out of the bore
};
enum class ReloadStage : uint8_t { Start, Drop, Grab, Insert, Seat, Release, Done };
const char* reloadStageName(ReloadStage s);

// What R does now (None: nothing to do).
ReloadKind reloadKindFor(const GunState& g, GunModel m);
// What a trigger pull does with a stoppage up: the instinctive tap-rack (None: nothing helps).
ReloadKind triggerClearFor(const GunState& g);
// How long it takes (seconds; shells: per shell). `baseSeconds`: the weapon's reload time.
float reloadDuration(GunModel m, ReloadKind kind, float baseSeconds);
// Where a reload is at a fraction 0..1 of its time.
ReloadStage stageAt(ReloadKind kind, float fraction);
// Carries out the stages from `from` (exclusive) to `to` (inclusive):
// Drop takes the magazine out (part-used ones go back in the pouch, empties
// are dropped), Seat puts the fullest spare in, Release chambers a round.
void reloadStages(GunState& g, GunModel m, ReloadKind kind, ReloadStage from, ReloadStage to);
// One shell in (Shells reloads); true while more fit and there are more.
bool loadShell(GunState& g, GunModel m);

// The slot's default model (the gun Redline always had), for callers that only know the slot.
inline bool ammoFits(WeaponId id, AmmoKind k) { return ammoFits(defaultModel(id), k); }
inline RoundSpec roundFor(WeaponId id, AmmoKind k) { return roundFor(defaultModel(id), k); }
inline int pelletsFor(WeaponId id, AmmoKind k) { return pelletsFor(defaultModel(id), k); }
inline void addRounds(GunState& g, WeaponId id, int r, int l) { addRounds(g, defaultModel(id), r, l); }
inline void loadFresh(GunState& g, WeaponId id, int r, int l) { loadFresh(g, defaultModel(id), r, l); }
inline float stoppageChance(WeaponId id, const GunState& g, const GunConditions& c)
{
    return stoppageChance(defaultModel(id), g, c);
}
inline Stoppage pickStoppage(WeaponId id, float u) { return pickStoppage(defaultModel(id), u); }
inline TriggerResult pullTrigger(GunState& g, WeaponId id, const GunConditions& c, float a, float b, float h,
                                 Stoppage force = Stoppage::None)
{
    return pullTrigger(g, defaultModel(id), c, a, b, h, force);
}
inline void hangFireGoesOff(GunState& g, WeaponId id) { hangFireGoesOff(g, defaultModel(id)); }
inline ReloadKind reloadKindFor(const GunState& g, WeaponId id) { return reloadKindFor(g, defaultModel(id)); }
inline float reloadDuration(WeaponId id, ReloadKind k, float s) { return reloadDuration(defaultModel(id), k, s); }
inline void reloadStages(GunState& g, WeaponId id, ReloadKind k, ReloadStage a, ReloadStage b)
{
    reloadStages(g, defaultModel(id), k, a, b);
}
inline bool loadShell(GunState& g, WeaponId id) { return loadShell(g, defaultModel(id)); }

// Cleaned at a gun counter or with a kit (G7).
inline void clean(GunState& g) { g.condition = 0.0f; }

} // namespace sandbox::combat
