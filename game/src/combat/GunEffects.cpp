#include "GunEffects.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

namespace sandbox::combat {

namespace {

constexpr float kPi = 3.14159265358979f;

// Barrel length from grip-to-muzzle: a handgun's slide sits over the hand, a long
// gun's receiver and chamber take ~20 cm before the barrel starts.
float barrelLength(const GunSpec& g)
{
    const bool handgun = g.slot == WeaponId::Pistol;
    return std::max(0.07f, g.muzzle - (handgun ? 0.035f : 0.2f));
}

} // namespace

MuzzleFlash muzzleFlash(GunModel m, AmmoKind ammo, uint16_t attachments)
{
    MuzzleFlash f;
    if (m == GunModel::None || m == GunModel::Tazzer)
        return f; // (a stun gun's nitrogen charge: no flame)
    const GunSpec& g = gunSpec(m);
    const RoundSpec r = roundFor(m, ammo);
    const float bore = g.slot == WeaponId::Shotgun ? 0.0185f : r.diameterM; // (a shotgun's bore, not one pellet)
    const float area = kPi * bore * bore * 0.25f;
    const float barrel = barrelLength(g);
    // Gas left per barrel volume (g per cm^3) -> muzzle pressure (bar), calibrated so a
    // 14.5" 5.56 carbine leaves ~1,000 bar.
    const float density = g.chargeKg * 1000.0f / std::max(area * 1e4f * barrel * 100.0f, 1e-3f);
    const float subsonic = ammo == AmmoKind::Subsonic ? 0.7f : 1.0f; // a lighter charge
    f.pressureBar = std::clamp(5900.0f * density * subsonic, 20.0f, 2500.0f);
    // Primary flash: a short white core a few bores long, growing with the charge.
    f.primaryLength = std::clamp(0.03f + 18.0f * std::sqrt(g.chargeKg), 0.03f, 0.3f);
    f.primaryRadius = std::clamp(bore * 2.0f, 0.008f, 0.04f);
    // The Mach disk: x = 0.67 d sqrt(Pe / Pa).
    if (f.pressureBar > 50.0f) {
        f.machDisk = 0.67f * bore * std::sqrt(f.pressureBar / 1.013f);
        f.machRadius = f.machDisk * 0.25f;
    }
    // Secondary flash: the gas leaves hot and fuel-rich enough to burn in the air when
    // the muzzle pressure is high: short-barrelled rifles light up, a long hunting
    // barrel or a 9 mm pistol barely glows.
    f.secondary = f.pressureBar > 600.0f ? std::clamp(0.06f + 0.00035f * (f.pressureBar - 600.0f), 0.06f, 0.5f) : 0.0f;
    f.smoke = std::clamp(g.chargeKg * 1000.0f / 3.0f, 0.15f, 1.0f);
    f.duration = 1.0f / 60.0f * (f.secondary > 0.0f ? 3.0f : 2.0f);
    // Muzzle devices: built-in brakes, compensators, suppressors.
    if (m == GunModel::Kalashnicough)
        f.sideJet = glm::normalize(glm::vec3(-0.6f, 1.0f, 0.2f)) * 0.12f; // the slant brake pushes the muzzle down-left
    if (m == GunModel::HairClip) {
        f.sideJet = glm::vec3(1.0f, 0.0f, -0.15f) * 0.5f; // the arrowhead brake: two big side blasts
        f.secondary = std::max(f.secondary, 0.35f);
    }
    if (attachments & bit(Attachment::Compensator))
        f.sideJet = glm::vec3(0.0f, 1.0f, 0.1f) * 0.1f;
    f.cylinderGap = g.action == ActionKind::Revolver;
    if (attachments & bit(Attachment::Suppressor)) {
        // The baffles keep the burning gas in: the first-round pop (oxygen in the can) aside, nothing.
        f.primaryLength *= 0.15f;
        f.machDisk = 0.0f;
        f.secondary = 0.0f;
        f.sideJet = glm::vec3(0.0f);
        f.smoke *= 0.6f;
    }
    return f;
}

SpentCase spentCase(GunModel m)
{
    SpentCase c;
    if (m == GunModel::None)
        return c;
    const GunSpec& g = gunSpec(m);
    const RoundSpec& r = g.round;
    // Case size from the calibre: rough real dimensions.
    c.radius = std::max(0.0031f, r.diameterM * 0.56f);
    c.length = r.diameterM < 0.006f && r.muzzleSpeed < 400.0f ? 0.0155f // .22 LR
               : r.massKg > 0.03f                                     ? 0.099f  // .50 BMG
               : r.muzzleSpeed > 600.0f                               ? (r.diameterM < 0.006f ? 0.045f : 0.051f)
               : r.muzzleSpeed > 420.0f                               ? 0.033f  // .357 / .50 AE
                                                                      : 0.0215f;
    if (m == GunModel::Kalashnicough) {
        c.finish = CaseFinish::SteelLacquer; // cheap steel-cased 7.62x39
        c.length = 0.039f;
    }
    if (m == GunModel::MarlinBrando || m == GunModel::Wimpchester)
        c.finish = CaseFinish::Brass;
    if (m == GunModel::SevenHundredTac || m == GunModel::DessertEagle)
        c.finish = CaseFinish::Nickel;
    // Where and how fast the action throws it (gun frame: -X right, +Y up, +Z forward).
    c.direction = {-1.0f, 0.5f, -0.25f}; // most: right, up, a little back
    c.speed = 3.5f;
    switch (g.action) {
    case ActionKind::Pump:
    case ActionKind::Lever:
    case ActionKind::Bolt:
        c.delay = g.action == ActionKind::Bolt ? 0.45f : 0.3f; // when the hand works it
        c.speed = 1.6f;
        c.direction = {-1.0f, 0.8f, -0.1f};
        break;
    case ActionKind::Revolver:
    case ActionKind::Break:
        c.onShot = false; // they stay in the cylinder or the barrels until it's opened
        c.speed = 0.6f;
        c.direction = {0.0f, -1.0f, -0.3f};
        break;
    case ActionKind::Single:
        // A stun-gun cartridge drops nothing on firing, but spits its ID tags (AFIDs) out front.
        c.finish = CaseFinish::Confetti;
        c.count = 20;
        c.direction = {0.0f, 0.2f, 1.0f};
        c.speed = 4.0f;
        c.length = 0.003f;
        c.radius = 0.0025f;
        break;
    default: break;
    }
    if (g.slot == WeaponId::Shotgun && g.action != ActionKind::Break)
        c.finish = CaseFinish::ShotHull;
    if (g.slot == WeaponId::Shotgun) {
        c.radius = 0.0105f;
        c.length = 0.07f;
    }
    // Particular throwers.
    switch (m) {
    case GunModel::Kalashnicough: c.direction = {-1.0f, 0.35f, 0.6f}; c.speed = 6.5f; break; // forward and far
    case GunModel::M4Ever:
    case GunModel::ScarredH: c.direction = {-1.0f, 0.25f, 0.15f}; c.speed = 4.5f; break;     // 3 to 4 o'clock
    case GunModel::MpFive: c.direction = {-1.0f, 0.3f, 0.4f}; c.speed = 7.0f; break;         // the fluted chamber flings
    case GunModel::SawTooth: c.direction = {0.0f, -1.0f, 0.0f}; c.speed = 2.0f; break;      // straight down
    case GunModel::HairClip: c.speed = 5.0f; break;
    case GunModel::PocketRocket: c.speed = 2.5f; c.direction = {-1.0f, 0.8f, -0.4f}; break;
    default: break;
    }
    c.direction = glm::normalize(c.direction);
    return c;
}

float caseRestitution(SurfaceKind ground)
{
    switch (ground) {
    case SurfaceKind::Concrete:
    case SurfaceKind::Brick: return 0.45f;
    case SurfaceKind::Asphalt: return 0.38f;
    case SurfaceKind::Steel:
    case SurfaceKind::SheetMetal: return 0.5f;
    case SurfaceKind::Wood:
    case SurfaceKind::Generic: return 0.3f;
    case SurfaceKind::Ice: return 0.4f;
    case SurfaceKind::Soil: return 0.1f;
    case SurfaceKind::Foliage: return 0.05f;
    case SurfaceKind::Water: return 0.0f;
    default: return 0.3f;
    }
}

ImpactLook impactLook(SurfaceKind material, float energyJ, bool exit, bool ricochet)
{
    ImpactLook l;
    // Size with the energy delivered: a 9 mm at the muzzle (~500 J) is 1.
    const float s = std::clamp(std::sqrt(std::max(energyJ, 1.0f) / 500.0f), 0.35f, 4.0f);
    const auto n = [&](float k) { return int(std::round(k * s)); };
    l.decalSize = std::clamp(0.7f + 0.3f * s, 0.6f, 2.2f) * (exit ? 1.6f : 1.0f);
    switch (material) {
    case SurfaceKind::Concrete:
        l.dust = {0.62f, 0.6f, 0.56f}, l.dustCount = n(5), l.dustSize = 0.04f;
        l.chips = {0.5f, 0.49f, 0.46f}, l.chipCount = n(6);
        l.ring = {0.48f, 0.47f, 0.44f};
        break;
    case SurfaceKind::Brick:
        l.dust = {0.62f, 0.38f, 0.28f}, l.dustCount = n(5), l.dustSize = 0.04f;
        l.chips = {0.5f, 0.24f, 0.16f}, l.chipCount = n(6);
        l.ring = {0.46f, 0.26f, 0.2f};
        break;
    case SurfaceKind::Asphalt:
        l.dust = {0.36f, 0.35f, 0.34f}, l.dustCount = n(4);
        l.chips = {0.12f, 0.12f, 0.12f}, l.chipCount = n(5);
        l.ring = {0.16f, 0.16f, 0.16f};
        break;
    case SurfaceKind::Drywall:
        // A white cloud of gypsum, a clean round hole (exits blow out a bigger crater).
        l.dust = {0.92f, 0.91f, 0.88f}, l.dustCount = n(8), l.dustSize = 0.05f;
        l.chips = {0.9f, 0.9f, 0.88f}, l.chipCount = n(3);
        l.ring = {0.8f, 0.79f, 0.76f};
        break;
    case SurfaceKind::Wood:
    case SurfaceKind::Generic:
        l.dust = {0.6f, 0.5f, 0.38f}, l.dustCount = n(3);
        l.chips = {0.62f, 0.45f, 0.26f}, l.chipCount = n(7); // splinters
        l.ring = {0.5f, 0.38f, 0.24f};
        break;
    case SurfaceKind::Steel:
        // Steel stops or turns lead; jacket and core shed hot fragments: sparks, no dust.
        l.sparks = n(9);
        l.ring = {0.55f, 0.55f, 0.56f}; // a bright lead smear
        l.hole = {0.5f, 0.5f, 0.52f};
        l.decalSize *= 0.8f;
        break;
    case SurfaceKind::SheetMetal:
        l.sparks = n(5);
        l.ring = {0.62f, 0.62f, 0.63f}; // bare metal round a punched hole
        break;
    case SurfaceKind::Glass:
    case SurfaceKind::CarGlass:
        l.shards = true;
        l.chips = {0.75f, 0.82f, 0.85f}, l.chipCount = n(material == SurfaceKind::CarGlass ? 14 : 20);
        l.ring = {0.85f, 0.88f, 0.9f}; // the star of cracks round it
        l.decalSize *= 1.6f;
        break;
    case SurfaceKind::Soil:
        // Dirt thrown up in a plume, no lasting hole worth drawing.
        l.dust = {0.42f, 0.34f, 0.24f}, l.dustCount = n(7), l.dustSize = 0.05f;
        l.chips = {0.3f, 0.24f, 0.17f}, l.chipCount = n(8);
        l.decal = false;
        break;
    case SurfaceKind::Foliage:
        l.leaves = true;
        l.chips = {0.2f, 0.34f, 0.12f}, l.chipCount = n(6);
        l.decal = false;
        break;
    case SurfaceKind::Water:
        l.splash = true;
        l.dust = {0.85f, 0.9f, 0.92f}, l.dustCount = n(6);
        l.decal = false;
        break;
    case SurfaceKind::Ice:
        l.dust = {0.92f, 0.95f, 0.98f}, l.dustCount = n(5);
        l.chips = {0.85f, 0.92f, 0.96f}, l.chipCount = n(8);
        l.ring = {0.9f, 0.94f, 0.97f};
        break;
    case SurfaceKind::Rubber:
        l.dust = {0.4f, 0.4f, 0.4f}, l.dustCount = n(6);
        l.chips = {0.05f, 0.05f, 0.05f}, l.chipCount = n(6);
        l.decal = false;
        break;
    case SurfaceKind::Flesh:
        l.decal = false;
        break;
    default: break;
    }
    if (ricochet) {
        // A glancing hit: a scuff and a few sparks off hard things, no hole.
        l.sparks += material == SurfaceKind::Concrete || material == SurfaceKind::Asphalt || material == SurfaceKind::Brick
                        ? n(3)
                        : 0;
        l.decalSize *= 0.6f;
        l.dustCount = (l.dustCount + 1) / 2;
    }
    return l;
}

} // namespace sandbox::combat
