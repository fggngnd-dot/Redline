#pragma once
// What the rest of the world can know about fighting, without knowing how
// it works: is the player holding a weapon, aiming it, where were shots
// fired and how far they could be heard. Pedestrians, drivers and (later)
// the police read this to decide when to stare, flee, hide or call it in.
//
// Deliberately tiny, with no other game headers, so AI code can include it
// on its own.

#include <glm/vec3.hpp>

#include <deque>

namespace sandbox::combat {

enum class WeaponClass { None, Melee, Handgun, Smg, Rifle, Shotgun, Bow, Explosive };

// One shot (or one melee hit) somebody could notice.
struct Gunshot {
    glm::vec3 position{0.0f};  // where it was fired from
    glm::vec3 direction{0.0f}; // which way
    glm::vec3 hitPoint{0.0f};  // where it landed
    float loudness = 0.0f;     // metres away people can still hear it
    double time = 0.0;         // simulation seconds (see CombatNoise::now)
    WeaponClass weapon = WeaponClass::None;
};

struct CombatNoise {
    double now = 0.0; // simulation seconds since the start

    // The player right now.
    WeaponClass drawn = WeaponClass::None; // what's in their hands (None = empty hands / fists)
    bool aiming = false;                   // weapon raised and pointing
    glm::vec3 shooterPosition{0.0f};       // the player's chest
    glm::vec3 aimOrigin{0.0f}, aimDirection{0.0f, 0.0f, 1.0f};
    bool inCar = false;

    // Shots and hits of the last few seconds, oldest first.
    std::deque<Gunshot> recent;

    // Does someone standing at `listener` see a weapon in the player's hands
    // (a gun out within `sight` metres)?
    bool weaponVisibleFrom(const glm::vec3& listener, float sight = 35.0f) const;
    // Is the player aiming at (roughly) this point?
    bool aimingAt(const glm::vec3& point, float toleranceMetres = 1.2f) const;
    // The loudest recent shot heard at `listener` in the last `seconds`
    // (nullptr if none). Bullets landing close by count too.
    const Gunshot* heardShot(const glm::vec3& listener, float seconds = 3.0f) const;
};

} // namespace sandbox::combat
