#pragma once
// Every gun in Kaskaw (gunplay G4b): 26 parodies of real types, each with
// that type's real calibre, capacity, weight and muzzle speed, so the physics
// (Ballistics.h, GunHandling.h, Firearm.h) does the balancing. Figures are
// typical published ones for the real type (approximate); see the gunplay plan
// doc's roster table.
//
// A gun fills one of the weapon slots (WeaponId: Pistol, Smg, Rifle, Shotgun,
// HuntingRifle for the precision rifles); each slot holds one model at a time
// (Combat::fit). The slot's default model is the one Redline always had.

#include "Ballistics.h"
#include "Weapons.h"

#include <cstdint>

namespace sandbox::combat {

// Saved by number: add new guns before Count, never reorder.
enum class GunModel : uint8_t {
    None,
    // Handguns
    Glockenspiel, MutualPeace, ColdM1911, PocketRocket, SixPack, DessertEagle, Plinker, Tazzer,
    // Sub-machine guns and machine pistols
    UziDoesIt, MpFive, MacNCheese, Typewriter,
    // Rifles
    Kalashnicough, M4Ever, ScarredH, RanchHand, TenTwentyTwo, SawTooth,
    // Precision and hunting rifles
    MarlinBrando, Wimpchester, SevenHundredTac, HairClip,
    // Shotguns
    Mossbird, BellyNelli, CoachGun, BeanBag,
    Count
};
constexpr int kGunModelCount = int(GunModel::Count);

enum class ActionKind : uint8_t {
    SemiLockBack, // pistols, most SMGs: the slide/bolt locks open on an empty magazine
    SemiNoLock,   // the AK and the like: no hold-open, the empty reload ends with a rack
    Pump,         // cycled by hand after every shot
    Bolt,         // likewise
    Lever,        // likewise (a lever)
    Revolver,     // double action: no slide, no feed stoppages, all six dumped at once
    Break,        // a break-open double: two barrels, opened and loaded by hand
    Single,       // one shot, then reload (the stun gun's cartridge)
};

struct GunSpec {
    const char* name;
    const char* blurb;
    const char* realType;  // what it's a parody of (the HUD's small print, the doc's reference board)
    const char* file;      // the Blender model (assets/models/guns/<file>.glb), null = the slot's default model
    WeaponId slot;
    RoundSpec round;       // one projectile (shotguns: one pellet)
    int pellets;           // projectiles per shot
    int capacity;          // the magazine, tube, cylinder or belt
    float massKg;          // loaded
    float roundsPerMinute;
    bool automatic;
    ActionKind action;
    float reloadSeconds;   // whole magazine (shell by shell: per shell)
    bool byShell;
    float damage;          // per projectile (a person has 100), tuned at the muzzle
    float loudness;        // metres people hear it
    float muzzle;          // grip to muzzle (m)
    float spreadHip, spreadAimed; // degrees
    bool lessLethal;       // stun gun, bean bags: hurts and drops people, rarely kills
    // Handling (GunHandling.h).
    float chargeKg, ejectaKg, gasSpeed, boreHeightM, inertia, stiffnessHz, cameraShare, aimUpSeconds, swayScale;
    float patternDegrees, patternDrift;
    uint32_t patternSeed;
};

const GunSpec& gunSpec(GunModel m);
// The model a slot holds unless something else is fitted (the guns Redline always had).
GunModel defaultModel(WeaponId slot);
// Which roster entries fit a slot, in roster order.
bool fitsSlot(GunModel m, WeaponId slot);

// The weapon-grid stat bars (0..1): damage (energy on target), accuracy,
// handling (how fast and steady it is to aim), range (how well the round carries), fire rate.
struct GunStats {
    float damage, accuracy, handling, range, fireRate;
};
GunStats gunStats(GunModel m);

// The weapon-table entry for a model: its slot's entry with the model's figures
// in (a slot's default model gives exactly weaponInfo(slot)); None: fists.
const WeaponInfo& weaponInfo(GunModel m);
// Bore angle that puts the model's round on its zero.
float zeroOf(GunModel m);

} // namespace sandbox::combat
