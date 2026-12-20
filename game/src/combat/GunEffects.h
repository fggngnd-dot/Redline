#pragma once
// What a shot looks like (gunplay G5), worked out from the gun and the round
// rather than drawn the same for everything:
//
//  * The muzzle flash in its four real parts. The primary flash is the hot
//    gas at the muzzle; the intermediate flash is the bright "Mach disk"
//    where the under-expanded jet shocks down, about 0.67 bore diameters times
//    the square root of the muzzle-to-air pressure ratio out (Ashkenas &
//    Sherman); the secondary flash is unburnt powder gas catching fire in the
//    air when the jet leaves hot and at high pressure: an orange ball from
//    short-barrelled rifles, next to none from a long barrel; and the smoke. Muzzle pressure comes from the gas left
//    per barrel volume: a 14.5" 5.56 leaves ~1,000 bar, a 9 mm pistol ~350, a
//    12-gauge ~80. Brakes and compensators throw it sideways or up; a
//    revolver also spits from the cylinder gap; a suppressor keeps it in.
//  * The spent case: its size and finish (brass, lacquered steel, a plastic
//    hull, a .22's tiny rim), where the action throws it (an AR to 3-4
//    o'clock, an AK forward and far, a belt-fed straight down, a pump or lever
//    only when worked, a revolver not at all until it's emptied), how fast,
//    and how it bounces on what it lands on.
//  * The hit, per material: dust or splinters or sparks or a splash, sized by
//    the energy the bullet arrived with, and the mark it leaves.

#include "Attachments.h"
#include "Ballistics.h"
#include "Firearm.h"
#include "GunRoster.h"

#include <glm/vec3.hpp>

namespace sandbox::combat {

struct MuzzleFlash {
    float pressureBar = 0.0f;   // gas pressure at the muzzle as the bullet leaves
    float primaryLength = 0.0f; // m: the white-hot core
    float primaryRadius = 0.0f;
    float machDisk = 0.0f;      // m out from the muzzle (0: none to speak of)
    float machRadius = 0.0f;
    float secondary = 0.0f;     // m radius of the orange ball (0: no secondary flash)
    float smoke = 0.0f;         // 0..1 how much smoke hangs
    glm::vec3 sideJet{0.0f};    // gun frame: where ports throw gas (0 = none); length = how far
    bool cylinderGap = false;   // a revolver's side spit
    float duration = 0.0f;      // seconds it's drawn (real: ~2 ms; drawn a frame or two)
};
// `attachments`: bit(Attachment) on the gun (a suppressor or compensator changes it).
MuzzleFlash muzzleFlash(GunModel m, AmmoKind ammo, uint16_t attachments);

enum class CaseFinish : uint8_t { Brass, SteelLacquer, Nickel, ShotHull, Confetti };
struct SpentCase {
    float length = 0.019f, radius = 0.0049f; // m
    CaseFinish finish = CaseFinish::Brass;
    glm::vec3 direction{-1.0f, 0.4f, -0.2f}; // gun frame: +Z out the muzzle, +Y up, -X the right side (the port)
    float speed = 3.0f;                      // m/s off the gun
    float delay = 0.0f;                      // seconds after the shot (pump, lever, bolt: when worked)
    bool onShot = true;                      // false: nothing comes out when it fires (revolver, double)
    int count = 1;                           // stun-gun ID tags: a puff of tiny confetti
};
SpentCase spentCase(GunModel m);
// How much of its speed a case keeps bouncing off a surface (and whether it skitters or thuds).
float caseRestitution(SurfaceKind ground);

struct ImpactLook {
    glm::vec3 dust{0.5f};   // colour of the puff
    int dustCount = 0;
    float dustSize = 0.03f;
    glm::vec3 chips{0.3f};  // bits knocked off
    int chipCount = 0;
    int sparks = 0;
    bool splash = false;    // water: a column, no hole
    bool shards = false;    // glass
    bool leaves = false;
    // The mark it leaves: the hole's colour, the ring around it, and their size.
    bool decal = true;
    glm::vec3 hole{0.02f}, ring{0.3f};
    float decalSize = 1.0f;
};
// `energyJ`: what the bullet arrived with. `exit`: the hole on the far side (spall, bigger).
ImpactLook impactLook(SurfaceKind material, float energyJ, bool exit, bool ricochet);

} // namespace sandbox::combat
