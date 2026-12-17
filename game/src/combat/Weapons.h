#pragma once
// Every weapon in the game: what it's called, how it shoots, how it's held.
// Names are playful parodies, like the rest of Kaskaw's brands.

#include "CombatEvents.h"

#include <array>

namespace sandbox::combat {

enum class WeaponId { Fists, Knife, Bat, Pistol, Smg, Rifle, Shotgun, HuntingRifle, Bow, Count };
constexpr int kWeaponCount = int(WeaponId::Count);

// How the weapon is held, which decides the arm pose.
enum class HoldStyle { Empty, Knife, Bat, Pistol, LongGun, Bow };

struct WeaponInfo {
    const char* name;     // on the weapon wheel
    const char* blurb;    // one line under it
    WeaponClass cls;
    HoldStyle hold;
    bool automatic;       // hold the trigger to keep firing
    bool usableInCar;     // one-handed: can be fired out of a car window
    int pellets;          // shots per trigger pull (shotgun > 1)
    float damage;         // per pellet / per hit (a person has 100)
    float roundsPerMinute;
    int magazine;         // 0 = melee (no ammo)
    int startAmmo;        // spare rounds on pick-up
    float reloadSeconds;  // whole magazine (shotgun: per shell)
    bool reloadsByShell;
    // Accuracy: the cone (degrees) bullets land in.
    float spreadHip, spreadAimed, spreadPerShot, spreadMax;
    float spreadRecovery; // degrees per second back toward steady
    // Recoil: how far the view kicks per shot (degrees).
    float recoilPitch, recoilYaw;
    float range;          // metres
    float push;           // impulse on what it hits, N·s per pellet (exaggerated for fun)
    float muzzle;         // grip to muzzle, metres
    float loudness;       // metres people can hear it
    // Melee.
    float reach, swingSeconds, hitAt; // hitAt: 0..1 through the swing
};

const WeaponInfo& weaponInfo(WeaponId id);
inline bool isFirearm(WeaponId id) { return weaponInfo(id).magazine > 0; } // (the bow counts: it has arrows to nock)
// Weapons that shoot something you can watch fly (arrows), rather than a bullet that lands at once.
inline bool isProjectile(WeaponId id) { return id == WeaponId::Bow; }
// Aiming looks through a scope.
inline bool hasScope(WeaponId id) { return id == WeaponId::HuntingRifle; }

} // namespace sandbox::combat
