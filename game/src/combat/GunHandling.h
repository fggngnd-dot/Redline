#pragma once
// How a gun handles (gunplay G2): recoil from real momentum, the shooter's
// muscles soaking it up, learnable spray patterns, the time it takes to bring
// the sights up, and the sway of breathing and a racing heart.
//
// Recoil starts from conservation of momentum. The bullet (and the wad, for a
// shotgun) leaves at muzzle speed and the powder gas leaves faster still
// (about 1.5x muzzle speed for pistols and shotguns, 1.75x for rifles), so the
// gun gets the opposite impulse:
//     J = m_bullet * v + m_charge * k_gas * v          (N·s)
//     free recoil speed  V = J / M_gun,  energy  E = J^2 / (2 M_gun)
// Checked against the free-recoil table on Wikipedia ("Free recoil"): a Glock
// 17 is ~7.7 J, an M16 6.4 J, an AKM 7.2 J, a 12-gauge field gun ~30 J and a
// .30-06 hunting rifle ~20 J (tests/BallisticsChecks: the "recoil" group).
//
// The bore sits above the hand (or the shoulder pocket), so the impulse also
// twists the gun muzzle-up: angular impulse J*h about the pivot. The shooter's
// arms are a stiff spring with a damper (a natural frequency of ~2.5-3 Hz,
// about critically damped), so the muzzle flips up and settles back on its
// own; what the shooter doesn't fight off stays as muzzle climb, which is
// what the camera follows (cameraShare).
//
// Spray patterns: each gun pushes sideways the same way every burst (a seeded
// curve per gun, plus a little noise), so a player can learn to pull against
// it, as with the real guns' known tendencies (an AK walks up and right).

#include "Ballistics.h"
#include "Weapons.h"

#include "GunRoster.h"

#include <glm/vec2.hpp>

namespace sandbox::combat {

struct GunHandling {
    float gunMassKg;      // loaded gun
    float ejectaKg;       // what leaves besides the bullet(s) counted in RoundSpec: shotgun wad, nothing else
    float chargeKg;       // powder
    float gasSpeed;       // powder gas speed / muzzle speed (1.5 pistol/shotgun, 1.75 rifle)
    float boreHeightM;    // bore axis above the pivot (wrist for one-handed guns, shoulder pocket for long guns)
    float inertia;        // kg·m², gun + arms turning about the pivot (bigger = less flip)
    float stiffnessHz;    // how fast the shooter's arms bring it back
    float cameraShare;    // the part of each flip that stays as climb (the camera follows it)
    float aimUpSeconds;   // hip to steady on the sights
    float swayScale;      // breathing sway (arms out = more, a stock on the shoulder = less)
    float patternDegrees; // how far sideways the spray pattern goes, per shot
    float patternDrift;   // steady sideways walk per shot of a burst (+ right)
    uint32_t patternSeed;
};
const GunHandling& handlingOf(WeaponId id);
// A roster model's handling (GunRoster.h); a slot's default model matches handlingOf(slot).
const GunHandling& handlingOf(GunModel m);
float recoilImpulse(GunModel m);
float freeRecoilEnergy(GunModel m);
float flipRate(GunModel m);
float flipPeakDegrees(GunModel m);
float patternYaw(GunModel m, int shot);

// Momentum the gun takes per shot (N·s), all pellets counted.
float recoilImpulse(WeaponId id);
// Free recoil speed (m/s) and energy (J) of the gun alone.
float freeRecoilSpeed(WeaponId id);
float freeRecoilEnergy(WeaponId id);
// The muzzle's starting spin (rad/s) from one shot.
float flipRate(WeaponId id);
// How far up (degrees) one shot flips the muzzle at its peak, before the arms bring it back.
float flipPeakDegrees(WeaponId id);

// The sideways push (degrees, + right) for the `shot`th round of a burst (0 = first).
// The same every burst for a gun, so it can be learned.
float patternYaw(WeaponId id, int shot);

// The gun's muzzle off the line of sight: a 2-D spring-damper (x = pitch up,
// y = yaw right, radians) kicked by each shot.
struct RecoilSpring {
    glm::vec2 angle{0.0f}, rate{0.0f};
    void kick(const glm::vec2& spin) { rate += spin; }
    void step(float dt, float stiffnessHz, float damping = 0.85f);
    void reset() { angle = rate = glm::vec2(0.0f); }
};

// Breathing and heart: where the sights drift to (degrees, x = pitch, y = yaw).
struct SwayInput {
    float time = 0.0f;       // seconds (the breathing's own clock)
    float stamina01 = 1.0f;  // 1 = rested, 0 = blown
    float stress01 = 0.15f;  // 0 calm .. 1 panicking
    float scale = 1.0f;      // the gun's swayScale
    float steady = 1.0f;     // 1 normal, ~0.15 holding the breath, >1 gasping after
};
// Heart rate (beats per minute) for a body this tired and scared.
float heartRate(float stamina01, float stress01);
glm::vec2 breathingSway(const SwayInput& in, float& breathPhase, float& heartPhase, float dt);

} // namespace sandbox::combat
