#include "Weapons.h"

#include <algorithm>
#include <glm/geometric.hpp>

namespace sandbox::combat {

namespace {

// name, blurb, class, hold, auto, in car, pellets, damage, rpm, mag, ammo, reload, by shell,
// spread hip/aimed/per shot/max, recovery, recoil pitch/yaw, range, push, muzzle, loudness, reach, swing, hitAt
const std::array<WeaponInfo, kWeaponCount> kWeapons = {{
    {"Fists", "Knuckle sandwich, no charge", WeaponClass::None, HoldStyle::Empty, false, false, 1, 14.0f, 120.0f, 0, 0,
     0.0f, false, 0, 0, 0, 0, 0, 0, 0, 0, 35.0f, 0.0f, 8.0f, 0.95f, 0.42f, 0.45f},
    {"Stiletto-Lite", "Folding knife. Sharp end goes in the other guy", WeaponClass::Melee, HoldStyle::Knife, false, false, 1,
     45.0f, 140.0f, 0, 0, 0.0f, false, 0, 0, 0, 0, 0, 0, 0, 0, 25.0f, 0.0f, 6.0f, 1.1f, 0.38f, 0.45f},
    {"Loserville Slugger", "Ash bat. Official ball-and-everything-else bat", WeaponClass::Melee, HoldStyle::Bat, false, false,
     1, 60.0f, 70.0f, 0, 0, 0.0f, false, 0, 0, 0, 0, 0, 0, 0, 0, 120.0f, 0.0f, 12.0f, 1.55f, 0.72f, 0.5f},
    {"Glockenspiel G19", "9 mm. Rings true every time", WeaponClass::Handgun, HoldStyle::Pistol, false, true, 1, 34.0f,
     360.0f, 15, 90, 1.45f, false, 2.4f, 0.55f, 0.7f, 6.0f, 7.0f, 2.4f, 0.7f, 140.0f, 22.0f, 0.15f, 190.0f, 0, 0, 0},
    {"Uzi Does It", "Compact 9 mm SMG. Sprays, prays, pays", WeaponClass::Smg, HoldStyle::Pistol, true, true, 1, 22.0f,
     900.0f, 32, 192, 1.85f, false, 3.4f, 1.3f, 0.32f, 7.0f, 9.0f, 1.05f, 0.65f, 110.0f, 16.0f, 0.24f, 170.0f, 0, 0, 0},
    {"Kalashni-Cough AK", "7.62 mm rifle. Coughs, never quits", WeaponClass::Rifle, HoldStyle::LongGun, true, false, 1, 42.0f,
     600.0f, 30, 150, 2.35f, false, 3.6f, 0.35f, 0.42f, 6.5f, 8.0f, 1.25f, 0.6f, 320.0f, 34.0f, 0.62f, 320.0f, 0, 0, 0},
    {"Mossbird 500", "12-gauge pump. Birds have nothing to do with it", WeaponClass::Shotgun, HoldStyle::LongGun, false, false,
     9, 17.0f, 75.0f, 8, 40, 0.52f, true, 4.6f, 3.4f, 1.2f, 7.0f, 6.0f, 5.5f, 1.4f, 55.0f, 11.0f, 0.68f, 260.0f, 0, 0, 0},
    {"Wimpchester Model 70", ".30-06 bolt action, 4x scope. One shot, one dinner", WeaponClass::Rifle, HoldStyle::LongGun, false,
     false, 1, 95.0f, 46.0f, 5, 20, 0.62f, true, 4.2f, 0.04f, 0.2f, 5.0f, 7.0f, 3.4f, 0.7f, 650.0f, 36.0f, 1.08f, 420.0f, 0, 0, 0},
    {"Bare Bones Compound Bow", "70 lb draw. Whisper quiet, rude at 40 yards", WeaponClass::Bow, HoldStyle::Bow, false, false, 1,
     85.0f, 50.0f, 1, 12, 0.85f, false, 3.0f, 0.25f, 0.2f, 3.0f, 6.0f, 0.6f, 0.2f, 160.0f, 14.0f, 0.45f, 9.0f, 0, 0, 0},
    // Explosives: the damage is the blast's (destruction/Blast.h charges), so 0 here.
    // A frag grenade: ~180 g of filler (about 0.25 kg of TNT), 4-5 s fuse from the lever flying off.
    {"Pine-Apple M67", "Frag grenade. Pull, throw, count to four, duck", WeaponClass::Explosive, HoldStyle::Throw, false, false, 1,
     0.0f, 60.0f, 1, 4, 0.55f, false, 0, 0, 0, 0, 0, 0, 0, 40.0f, 0.0f, 0.0f, 600.0f, 0, 0.9f, 0.52f},
    // A plastic charge with a radio detonator: sticks where it lands, G sets it off.
    {"Stick-Em-Up C4", "Plastic charge. Sticks to anything. G says goodbye", WeaponClass::Explosive, HoldStyle::Throw, false, false,
     1, 0.0f, 60.0f, 1, 4, 0.6f, false, 0, 0, 0, 0, 0, 0, 0, 30.0f, 0.0f, 0.0f, 700.0f, 0, 0.85f, 0.5f},
    // A shoulder-fired rocket: ~0.7 kg TNT warhead, 117 m/s off the tube, motor to ~290 m/s, self-destructs at ~920 m.
    {"Rocket Pocket RPG", "Shoulder-fired. Check your six for the back-blast", WeaponClass::Explosive, HoldStyle::Launcher, false,
     false, 1, 0.0f, 20.0f, 1, 3, 3.4f, false, 2.2f, 0.35f, 0.0f, 2.2f, 4.0f, 7.5f, 1.2f, 920.0f, 0.0f, 0.62f, 800.0f, 0, 0, 0},
}};

} // namespace

const WeaponInfo& weaponInfo(WeaponId id) { return kWeapons[size_t(std::clamp(int(id), 0, kWeaponCount - 1))]; }

bool CombatNoise::weaponVisibleFrom(const glm::vec3& listener, float sight) const
{
    if (drawn == WeaponClass::None || inCar)
        return false;
    return glm::length(listener - shooterPosition) < sight;
}

bool CombatNoise::aimingAt(const glm::vec3& point, float tolerance) const
{
    if (!aiming)
        return false;
    const glm::vec3 d = point - aimOrigin;
    const float along = glm::dot(d, aimDirection);
    if (along < 0.0f)
        return false;
    return glm::length(d - aimDirection * along) < tolerance + along * 0.02f;
}

const Gunshot* CombatNoise::heardShot(const glm::vec3& listener, float seconds) const
{
    const Gunshot* best = nullptr;
    float bestMargin = 0.0f;
    for (const Gunshot& g : recent) {
        if (now - g.time > double(seconds))
            continue;
        // Heard where it was fired, or where the bullet landed (whizz, crack, ricochet).
        const float fromGun = g.loudness - glm::length(listener - g.position);
        const float fromHit = std::min(g.loudness * 0.25f, 40.0f) - glm::length(listener - g.hitPoint);
        const float margin = std::max(fromGun, fromHit);
        if (margin > bestMargin) {
            bestMargin = margin;
            best = &g;
        }
    }
    return best;
}

} // namespace sandbox::combat
