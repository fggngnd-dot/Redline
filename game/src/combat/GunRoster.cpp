#include "GunRoster.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sandbox::combat {

namespace {

using D = DragModel;

// --- Calibres (one projectile each; RoundSpec in Ballistics.h) ---
// name, mass kg, diameter m, muzzle m/s, BC, drag model, pine cm, zero m, expands, sight height m
RoundSpec rnd(const char* c, float m, float d, float v, float bc, D model, float pen, float zero, bool exp, float sight)
{
    return RoundSpec{c, m, d, v, bc, model, pen, zero, exp, sight};
}
const RoundSpec k9 = rnd("9x19mm 124 gr FMJ", 0.0080f, 0.00901f, 360.0f, 0.150f, D::G1, 18.0f, 25.0f, false, 0.022f);
const RoundSpec k9Smg = rnd("9x19mm 124 gr FMJ", 0.0080f, 0.00901f, 400.0f, 0.150f, D::G1, 20.0f, 50.0f, false, 0.045f);
// Box O' Truth: .45 ACP ball through 7 pine boards (vs 9 mm's 8).
const RoundSpec k45 = rnd(".45 ACP 230 gr FMJ", 0.0149f, 0.01143f, 255.0f, 0.160f, D::G1, 15.0f, 25.0f, false, 0.022f);
const RoundSpec k45Smg = rnd(".45 ACP 230 gr FMJ", 0.0149f, 0.01143f, 280.0f, 0.160f, D::G1, 16.0f, 50.0f, false, 0.045f);
const RoundSpec k380 = rnd(".380 ACP 95 gr FMJ", 0.0062f, 0.00902f, 290.0f, 0.100f, D::G1, 11.0f, 10.0f, false, 0.012f);
const RoundSpec k357 = rnd(".357 Magnum 158 gr JSP", 0.0102f, 0.00907f, 440.0f, 0.190f, D::G1, 28.0f, 25.0f, false, 0.026f);
const RoundSpec k50AE = rnd(".50 AE 300 gr JHP", 0.0194f, 0.0127f, 470.0f, 0.180f, D::G1, 30.0f, 25.0f, true, 0.026f);
// .22 LR: 4 pine boards.
const RoundSpec k22 = rnd(".22 LR 40 gr", 0.0026f, 0.0057f, 330.0f, 0.120f, D::G1, 7.0f, 25.0f, false, 0.02f);
const RoundSpec k22Rifle = rnd(".22 LR 40 gr", 0.0026f, 0.0057f, 380.0f, 0.120f, D::G1, 8.0f, 50.0f, false, 0.04f);
const RoundSpec kProbes = rnd("stun probes", 0.0040f, 0.005f, 55.0f, 0.020f, D::G1, 0.5f, 5.0f, false, 0.01f);
const RoundSpec k762x39 = rnd("7.62x39mm 123 gr FMJ", 0.0080f, 0.00792f, 715.0f, 0.290f, D::G1, 45.0f, 100.0f, false, 0.055f);
// .223/5.56: all 12 boards "and still moving" (Box O' Truth); G7 BC of M855 ~0.151.
const RoundSpec k556 = rnd("5.56x45mm 62 gr M855", 0.0040f, 0.0057f, 900.0f, 0.151f, D::G7, 42.0f, 100.0f, false, 0.065f);
const RoundSpec k556Ranch = rnd("5.56x45mm 55 gr FMJ", 0.0036f, 0.0057f, 950.0f, 0.120f, D::G7, 40.0f, 100.0f, false, 0.05f);
const RoundSpec k556Saw = rnd("5.56x45mm 62 gr M855", 0.0040f, 0.0057f, 915.0f, 0.151f, D::G7, 42.0f, 100.0f, false, 0.07f);
const RoundSpec k762x51 = rnd("7.62x51mm 147 gr FMJ", 0.0095f, 0.00782f, 800.0f, 0.200f, D::G7, 55.0f, 100.0f, false, 0.06f);
const RoundSpec k3030 = rnd(".30-30 150 gr FP", 0.0097f, 0.00782f, 670.0f, 0.200f, D::G1, 40.0f, 100.0f, true, 0.03f);
const RoundSpec k3006 = rnd(".30-06 150 gr SP", 0.0097f, 0.00782f, 860.0f, 0.420f, D::G1, 50.0f, 200.0f, true, 0.038f);
const RoundSpec k308 = rnd(".308 Win 175 gr HPBT", 0.0113f, 0.00782f, 790.0f, 0.243f, D::G7, 55.0f, 100.0f, false, 0.045f);
// .50 BMG ball: 42 g at 860 m/s, ~15 kJ; goes through engine blocks.
const RoundSpec k50Bmg = rnd(".50 BMG 647 gr", 0.0420f, 0.01295f, 860.0f, 0.500f, D::G7, 150.0f, 100.0f, false, 0.065f);
const RoundSpec kBuck = rnd("12 ga 00 buck pellet", 0.0035f, 0.00838f, 400.0f, 0.050f, D::G1, 6.0f, 25.0f, false, 0.015f);
const RoundSpec kBuckShort = rnd("12 ga 00 buck pellet", 0.0035f, 0.00838f, 380.0f, 0.050f, D::G1, 6.0f, 15.0f, false, 0.01f);
const RoundSpec kBeanBag = rnd("12 ga bean bag", 0.0400f, 0.018f, 90.0f, 0.030f, D::G1, 0.3f, 15.0f, false, 0.015f);

enum class Family { Handgun, Smg, Rifle, Precision, Shotgun };

Family familyOf(WeaponId slot)
{
    switch (slot) {
    case WeaponId::Smg: return Family::Smg;
    case WeaponId::Rifle: return Family::Rifle;
    case WeaponId::HuntingRifle: return Family::Precision;
    case WeaponId::Shotgun: return Family::Shotgun;
    default: return Family::Handgun;
    }
}

struct Row {
    const char *name, *blurb, *realType, *file;
    WeaponId slot;
    RoundSpec round;
    int pellets, capacity;
    float mass, rpm;
    bool automatic;
    ActionKind action;
    float reload;
    bool byShell;
    float loudness, muzzle, spreadAimed;
    float charge;      // powder, kg
    float boreHeight;  // bore over the hand / shoulder
    bool lessLethal = false;
};

// Damage per projectile from the energy it carries, calibrated per family on
// the guns Redline always had (9 mm 34, 7.62x39 42, a 00 pellet 17, .30-06 95):
// the square root of energy keeps big rounds strong without one-shotting from a toe.
float damageFor(const Row& r)
{
    const float e = 0.5f * r.round.massKg * r.round.muzzleSpeed * r.round.muzzleSpeed;
    auto scaled = [&](float base, float baseJ) { return base * std::sqrt(std::max(e, 1.0f) / baseJ); };
    if (r.lessLethal)
        return 8.0f;
    switch (familyOf(r.slot)) {
    case Family::Smg: return std::min(60.0f, scaled(22.0f, 640.0f));
    case Family::Rifle: return std::min(70.0f, scaled(42.0f, 2045.0f));
    case Family::Precision: return std::min(160.0f, scaled(95.0f, 3587.0f));
    case Family::Shotgun: return scaled(17.0f, 280.0f);
    default: return std::min(80.0f, scaled(34.0f, 518.0f));
    }
}

GunSpec make(const Row& r)
{
    GunSpec g{};
    g.name = r.name;
    g.blurb = r.blurb;
    g.realType = r.realType;
    g.file = r.file;
    g.slot = r.slot;
    g.round = r.round;
    g.pellets = r.pellets;
    g.capacity = r.capacity;
    g.massKg = r.mass;
    g.roundsPerMinute = r.rpm;
    g.automatic = r.automatic;
    g.action = r.action;
    g.reloadSeconds = r.reload;
    g.byShell = r.byShell;
    g.damage = damageFor(r);
    g.loudness = r.loudness;
    g.muzzle = r.muzzle;
    g.spreadAimed = r.spreadAimed;
    g.lessLethal = r.lessLethal;
    g.chargeKg = r.charge;
    g.ejectaKg = r.slot == WeaponId::Shotgun && !r.lessLethal ? 0.004f : 0.0f;
    g.boreHeightM = r.boreHeight;
    const Family f = familyOf(r.slot);
    // Gas leaves faster than the bullet: ~1.5x for pistol and shotgun loads, ~1.75x for rifles.
    g.gasSpeed = f == Family::Rifle || f == Family::Precision ? 1.75f : 1.5f;
    // The arms and body turning about the hand (one-handed) or the shoulder: bigger with the gun's mass.
    switch (f) {
    case Family::Handgun:
        g.inertia = 0.012f + 0.021f * r.mass;
        g.stiffnessHz = 2.8f;
        g.cameraShare = 0.48f;
        g.aimUpSeconds = 0.16f + 0.06f * r.mass;
        g.swayScale = 1.1f + 0.15f * r.mass;
        g.spreadHip = 2.4f;
        break;
    case Family::Smg:
        g.inertia = 0.0287f * r.mass;
        g.stiffnessHz = 3.0f;
        g.cameraShare = 0.7f;
        g.aimUpSeconds = 0.2f + 0.025f * r.mass;
        g.swayScale = 1.0f;
        g.spreadHip = 3.4f;
        break;
    case Family::Shotgun:
        g.inertia = 0.0478f * r.mass;
        g.stiffnessHz = 2.2f;
        g.cameraShare = 0.6f;
        g.aimUpSeconds = 0.22f + 0.035f * r.mass;
        g.swayScale = 0.9f;
        g.spreadHip = 4.6f;
        break;
    case Family::Precision:
        g.inertia = 0.044f * r.mass;
        g.stiffnessHz = 2.2f;
        g.cameraShare = 0.55f;
        g.aimUpSeconds = 0.3f + 0.05f * r.mass;
        g.swayScale = 0.6f + 0.04f * r.mass;
        g.spreadHip = 4.2f;
        break;
    default:
        g.inertia = 0.054f * r.mass;
        g.stiffnessHz = 2.5f;
        g.cameraShare = 0.5f;
        g.aimUpSeconds = 0.24f + 0.037f * r.mass;
        g.swayScale = 0.65f + 0.04f * r.mass;
        g.spreadHip = 3.6f;
        break;
    }
    // Spray: the heavier the round for the gun, the wilder the walk; a seed per gun.
    g.patternDegrees = r.automatic ? 0.25f + std::min(0.5f, r.round.massKg * r.round.muzzleSpeed / r.mass * 0.12f) : 0.2f;
    g.patternDrift = 0.0f;
    uint32_t h = 2166136261u;
    for (const char* c = r.name; *c; ++c)
        h = (h ^ uint8_t(*c)) * 16777619u;
    g.patternSeed = h & 0xffffu;
    return g;
}

// The guns Redline always had keep their tuned handling (GunHandling's checks are built on them).
GunSpec tuned(GunSpec g, float mass, float charge, float gas, float bore, float inertia, float hz, float share, float aimUp,
              float sway, float pattern, float drift, uint32_t seed, float damage, float hip)
{
    g.massKg = mass, g.chargeKg = charge, g.gasSpeed = gas, g.boreHeightM = bore, g.inertia = inertia, g.stiffnessHz = hz;
    g.cameraShare = share, g.aimUpSeconds = aimUp, g.swayScale = sway, g.patternDegrees = pattern, g.patternDrift = drift;
    g.patternSeed = seed, g.damage = damage, g.spreadHip = hip;
    return g;
}

using A = ActionKind;
using W = WeaponId;

std::array<GunSpec, kGunModelCount> buildRoster()
{
    std::array<GunSpec, kGunModelCount> t{};
    t[0] = GunSpec{"Nothing", "", "", nullptr, W::Fists, k9, 1, 1, 0.0f, 60.0f, false, A::Single, 1.0f, false, 0.0f,
                   0.0f, 0.1f, 1.0f, 1.0f, false, 0.0f, 0.0f, 1.5f, 0.0f, 1.0f, 3.0f, 0.0f, 0.3f, 1.0f, 0.0f, 0.0f, 0u};
    auto set = [&](GunModel m, const Row& r) { t[size_t(m)] = make(r); };
    // name, blurb, real type, file, slot, round, pellets, capacity, mass, rpm, auto, action, reload, by shell,
    // loudness, muzzle, aimed spread, charge, bore height[, less lethal]
    set(GunModel::Glockenspiel, {"Glockenspiel G19", "9 mm. Rings true every time", "compact striker-fired pistol",
                                 "glockenspiel_g19", W::Pistol, k9, 1, 15, 0.80f, 360.0f, false, A::SemiLockBack, 1.45f,
                                 false, 190.0f, 0.15f, 0.55f, 0.00039f, 0.035f});
    set(GunModel::MutualPeace, {"Smitten & Wesson Mutual Peace 9", "Shy Town PD's sidearm. Mostly peaceful",
                                "police service pistol", "mutual_peace_9", W::Pistol, rnd("9x19mm 124 gr FMJ", 0.008f,
                                0.00901f, 370.0f, 0.15f, D::G1, 18.0f, 25.0f, false, 0.022f), 1, 17, 0.9f, 360.0f, false,
                                A::SemiLockBack, 1.5f, false, 190.0f, 0.16f, 0.5f, 0.00039f, 0.036f});
    set(GunModel::ColdM1911, {"Cold M1911 Gov't", ".45 ACP. Older than your grandpa, colder too", "1911 single-action pistol",
                              "cold_m1911", W::Pistol, k45, 1, 7, 1.2f, 300.0f, false, A::SemiLockBack, 1.6f, false, 185.0f,
                              0.17f, 0.5f, 0.00032f, 0.032f});
    set(GunModel::PocketRocket, {"Kel-Teck Pocket Rocket", ".380 in your jeans. Six and a prayer", "pocket pistol",
                                 "pocket_rocket", W::Pistol, k380, 1, 6, 0.3f, 300.0f, false, A::SemiLockBack, 1.4f, false,
                                 175.0f, 0.1f, 0.9f, 0.00023f, 0.03f});
    set(GunModel::SixPack, {"Rugged Six-Pack .357", "Six shots. Count them", "double-action revolver", "six_pack_357",
                            W::Pistol, k357, 1, 6, 1.2f, 150.0f, false, A::Revolver, 2.4f, false, 230.0f, 0.2f, 0.5f,
                            0.00065f, 0.045f});
    set(GunModel::DessertEagle, {"Dessert Eagle .50", "Two kilos of showing off", "gas-operated magnum pistol",
                                 "dessert_eagle", W::Pistol, k50AE, 1, 7, 2.1f, 200.0f, false, A::SemiLockBack, 1.9f, false,
                                 260.0f, 0.24f, 0.5f, 0.0021f, 0.05f});
    set(GunModel::Plinker, {"Rugged Mark IV Plinker", ".22 target pistol. Cans fear it", "rimfire target pistol",
                            "plinker_mk4", W::Pistol, k22, 1, 10, 1.0f, 300.0f, false, A::SemiLockBack, 1.5f, false, 120.0f,
                            0.2f, 0.3f, 0.00013f, 0.03f});
    set(GunModel::Tazzer, {"Tazzer Ten", "50,000 volts of think-again. One shot, then reload", "conducted energy weapon",
                           "tazzer_ten", W::Pistol, kProbes, 2, 1, 0.2f, 60.0f, false, A::Single, 2.2f, false, 15.0f,
                           0.12f, 1.2f, 0.0001f, 0.02f, true});
    set(GunModel::UziDoesIt, {"Uzi Does It", "Compact 9 mm SMG. Sprays, prays, pays", "open-bolt SMG", "uzi_does_it", W::Smg,
                              k9Smg, 1, 32, 3.0f, 900.0f, true, A::SemiLockBack, 1.85f, false, 170.0f, 0.24f, 1.3f, 0.00039f,
                              0.03f});
    set(GunModel::MpFive, {"Heckle & Coach MP-Five", "SWAT's favourite. Smooth as a rumour", "roller-delayed SMG", "mp_five",
                           W::Smg, k9Smg, 1, 30, 3.0f, 800.0f, true, A::SemiNoLock, 2.1f, false, 165.0f, 0.3f, 0.9f,
                           0.00039f, 0.028f});
    set(GunModel::MacNCheese, {"Mac-N-Cheese 10", ".45 at 1,100 a minute. Cheesy, not easy", "machine pistol",
                               "mac_n_cheese_10", W::Smg, k45Smg, 1, 30, 3.2f, 1100.0f, true, A::SemiLockBack, 1.9f, false,
                               175.0f, 0.2f, 1.8f, 0.00032f, 0.034f});
    set(GunModel::Typewriter, {"Shy Town Typewriter", "Fifty in the drum. Old Shy Town's favourite music",
                               "drum-fed SMG", "shy_town_typewriter", W::Smg, k45Smg, 1, 50, 5.5f, 700.0f, true,
                               A::SemiNoLock, 3.2f, false, 180.0f, 0.42f, 1.1f, 0.00032f, 0.035f});
    set(GunModel::Kalashnicough, {"Kalashni-Cough AK", "7.62 mm rifle. Coughs, never quits", "AK-pattern rifle",
                                  "kalashnicough_ak", W::Rifle, k762x39, 1, 30, 3.8f, 600.0f, true, A::SemiNoLock, 2.35f,
                                  false, 320.0f, 0.62f, 0.35f, 0.0016f, 0.045f});
    set(GunModel::M4Ever, {"Arm-a-Lite M4-Ever", "5.56 carbine. Forever on the rail", "M4-style carbine", "m4_ever", W::Rifle,
                           k556, 1, 30, 3.4f, 800.0f, true, A::SemiLockBack, 2.2f, false, 330.0f, 0.55f, 0.3f, 0.0016f,
                           0.022f});
    set(GunModel::ScarredH, {"FN Scarred-H", "7.62 NATO. The army's argument", "battle rifle", "scarred_h", W::Rifle,
                             k762x51, 1, 20, 4.3f, 600.0f, true, A::SemiLockBack, 2.5f, false, 360.0f, 0.62f, 0.25f, 0.0029f,
                             0.03f});
    set(GunModel::RanchHand, {"Rugged Ranch-Hand", "5.56 with a walnut stock. Coyotes beware", "ranch rifle", "ranch_hand",
                              W::Rifle, k556Ranch, 1, 20, 3.3f, 300.0f, false, A::SemiLockBack, 2.2f, false, 330.0f, 0.68f,
                              0.4f, 0.0016f, 0.04f});
    set(GunModel::TenTwentyTwo, {"Rugged 10/Twenty-Two", "Ten little .22s. Squirrels file complaints", "small-game rifle",
                                 "ten_twenty_two", W::Rifle, k22Rifle, 1, 10, 2.3f, 300.0f, false, A::SemiNoLock, 2.0f,
                                 false, 140.0f, 0.62f, 0.35f, 0.00013f, 0.035f});
    set(GunModel::SawTooth, {"Saw-Tooth Belt-Fed", "Two hundred rounds of no", "squad machine gun", "saw_tooth", W::Rifle,
                             k556Saw, 1, 200, 10.0f, 800.0f, true, A::SemiNoLock, 6.5f, false, 340.0f, 0.75f, 0.6f, 0.0016f,
                             0.03f});
    set(GunModel::MarlinBrando, {"Marlin' Brando 336", "Lever .30-30. Makes offers deer can't refuse",
                                 "lever-action rifle", "marlin_brando_336", W::HuntingRifle, k3030, 1, 6, 3.4f, 60.0f, false,
                                 A::Lever, 0.6f, true, 400.0f, 0.78f, 0.25f, 0.0021f, 0.04f});
    set(GunModel::Wimpchester, {"Wimpchester Model 70", ".30-06 bolt action, 4x scope. One shot, one dinner",
                                "bolt hunting rifle", "wimpchester_70", W::HuntingRifle, k3006, 1, 5, 4.0f, 46.0f, false,
                                A::Bolt, 0.62f, true, 420.0f, 1.08f, 0.04f, 0.0036f, 0.045f});
    set(GunModel::SevenHundredTac, {"Remmington Seven-Hundred Tac", ".308 for the police marksman. Heavy and patient",
                                    "police sniper rifle", "seven_hundred_tac", W::HuntingRifle, k308, 1, 5, 6.5f, 40.0f,
                                    false, A::Bolt, 2.4f, false, 430.0f, 1.12f, 0.03f, 0.0029f, 0.045f});
    set(GunModel::HairClip, {"Barrette Hair-Clip .50", "Fourteen kilos of end-of-the-argument", "anti-materiel rifle",
                             "hair_clip_50", W::HuntingRifle, k50Bmg, 1, 10, 14.0f, 120.0f, false, A::SemiNoLock, 3.6f, false,
                             700.0f, 1.3f, 0.03f, 0.0155f, 0.06f});
    set(GunModel::Mossbird, {"Mossbird 500", "12-gauge pump. Birds have nothing to do with it", "pump shotgun", "mossbird_500",
                             W::Shotgun, kBuck, 9, 8, 3.4f, 75.0f, false, A::Pump, 0.52f, true, 260.0f, 0.68f, 3.4f, 0.0018f,
                             0.05f});
    set(GunModel::BellyNelli, {"Belly-Nelli Super 90", "Semi-auto 12-gauge. Ask SWAT how fast", "semi-auto tactical shotgun",
                               "belly_nelli_90", W::Shotgun, kBuck, 9, 7, 3.9f, 300.0f, false, A::SemiNoLock, 0.5f, true,
                               260.0f, 0.68f, 3.2f, 0.0018f, 0.04f});
    set(GunModel::CoachGun, {"Grandpa's Coach Gun", "Two barrels, sawn short. Grandpa wasn't a nice man",
                             "sawn-off side-by-side", "coach_gun", W::Shotgun, kBuckShort, 9, 2, 2.7f, 400.0f, false,
                             A::Break, 1.6f, false, 270.0f, 0.42f, 4.0f, 0.0018f, 0.05f});
    set(GunModel::BeanBag, {"Bean-Bag Mossbird", "Less lethal. More bruised", "less-lethal shotgun", "bean_bag_mossbird",
                            W::Shotgun, kBeanBag, 1, 8, 3.4f, 75.0f, false, A::Pump, 0.52f, true, 160.0f, 0.68f, 1.0f,
                            0.0008f, 0.05f, true});
    // The five Redline always had keep the handling their checks were tuned on.
    // Their rounds are the slot rounds Ballistics.cpp always fired.
    for (W slot : {W::Pistol, W::Smg, W::Rifle, W::Shotgun, W::HuntingRifle})
        t[size_t(defaultModel(slot))].round = roundOf(slot);
    auto& g = t[size_t(GunModel::Glockenspiel)];
    g = tuned(g, 0.80f, 0.00039f, 1.5f, 0.035f, 0.029f, 2.8f, 0.48f, 0.22f, 1.25f, 0.25f, 0.0f, 0x51a7u, 34.0f, 2.4f);
    auto& u = t[size_t(GunModel::UziDoesIt)];
    u = tuned(u, 3.0f, 0.00039f, 1.5f, 0.030f, 0.086f, 3.0f, 0.70f, 0.28f, 1.0f, 0.45f, -0.08f, 0x0e2du, 22.0f, 3.4f);
    auto& k = t[size_t(GunModel::Kalashnicough)];
    k = tuned(k, 3.8f, 0.0016f, 1.75f, 0.045f, 0.206f, 2.5f, 0.5f, 0.38f, 0.8f, 0.35f, 0.15f, 0xa4c7u, 42.0f, 3.6f);
    auto& s = t[size_t(GunModel::Mossbird)];
    s = tuned(s, 3.4f, 0.0018f, 1.5f, 0.05f, 0.1625f, 2.2f, 0.6f, 0.34f, 0.9f, 0.4f, 0.0f, 0x7731u, 17.0f, 4.6f);
    auto& w = t[size_t(GunModel::Wimpchester)];
    w = tuned(w, 4.0f, 0.0036f, 1.75f, 0.045f, 0.176f, 2.2f, 0.55f, 0.5f, 0.75f, 0.2f, 0.0f, 0x30a6u, 95.0f, 4.2f);
    return t;
}

const std::array<GunSpec, kGunModelCount>& roster()
{
    static const std::array<GunSpec, kGunModelCount> t = buildRoster();
    return t;
}

} // namespace

const GunSpec& gunSpec(GunModel m) { return roster()[size_t(std::min(m, GunModel::BeanBag))]; }

GunModel defaultModel(WeaponId slot)
{
    switch (slot) {
    case WeaponId::Pistol: return GunModel::Glockenspiel;
    case WeaponId::Smg: return GunModel::UziDoesIt;
    case WeaponId::Rifle: return GunModel::Kalashnicough;
    case WeaponId::Shotgun: return GunModel::Mossbird;
    case WeaponId::HuntingRifle: return GunModel::Wimpchester;
    default: return GunModel::None;
    }
}

bool fitsSlot(GunModel m, WeaponId slot) { return m != GunModel::None && gunSpec(m).slot == slot; }

namespace {

WeaponInfo infoFor(GunModel m)
{
    if (m == GunModel::None)
        return weaponInfo(WeaponId::Fists);
    const GunSpec& g = gunSpec(m);
    if (defaultModel(g.slot) == m)
        return weaponInfo(g.slot);
    const WeaponInfo& base = weaponInfo(g.slot);
    WeaponInfo w = base;
    w.name = g.name;
    w.blurb = g.blurb;
    w.automatic = g.automatic;
    w.pellets = g.pellets;
    w.damage = g.damage;
    w.roundsPerMinute = g.roundsPerMinute;
    w.magazine = g.capacity;
    // The spare rounds you're handed scale with the magazine (a belt-fed gets one more belt, not three).
    w.startAmmo = std::max(g.capacity, int(float(base.startAmmo) * float(g.capacity) / float(std::max(1, base.magazine))));
    if (g.capacity >= 100)
        w.startAmmo = g.capacity;
    w.reloadSeconds = g.reloadSeconds;
    w.reloadsByShell = g.byShell;
    w.spreadHip = g.spreadHip;
    w.spreadAimed = g.spreadAimed;
    // Per-shot bloom follows the momentum against the gun's mass (felt recoil).
    const float kick = g.round.massKg * g.round.muzzleSpeed * float(g.pellets) / std::max(g.massKg, 0.2f);
    const float baseKick = roundOf(g.slot).massKg * roundOf(g.slot).muzzleSpeed * float(std::max(1, base.pellets)) /
                           std::max(gunSpec(defaultModel(g.slot)).massKg, 0.2f);
    w.spreadPerShot = base.spreadPerShot * std::clamp(kick / std::max(baseKick, 1e-3f), 0.3f, 3.0f);
    w.muzzle = g.muzzle;
    w.loudness = g.loudness;
    // One-handed in a car: handguns and the compact SMGs, not a 10 kg belt-fed or a 14 kg .50.
    w.usableInCar = base.usableInCar && g.massKg < 4.0f;
    w.range = base.range * std::clamp(g.round.muzzleSpeed / std::max(roundOf(g.slot).muzzleSpeed, 1.0f), 0.3f, 2.0f);
    if (g.lessLethal) {
        w.range = std::min(w.range, m == GunModel::Tazzer ? 7.6f : 40.0f); // the stun gun's wires are 7.6 m (25 ft)
        w.push *= 0.5f;
    }
    return w;
}

} // namespace

const WeaponInfo& weaponInfo(GunModel m)
{
    static const std::array<WeaponInfo, kGunModelCount> t = [] {
        std::array<WeaponInfo, kGunModelCount> a{};
        for (int i = 0; i < kGunModelCount; ++i)
            a[size_t(i)] = infoFor(GunModel(i));
        return a;
    }();
    return t[size_t(std::clamp(int(m), 0, kGunModelCount - 1))];
}

float zeroOf(GunModel m)
{
    static std::array<float, kGunModelCount> t = [] {
        std::array<float, kGunModelCount> a{};
        for (int i = 0; i < kGunModelCount; ++i)
            a[size_t(i)] = zeroAngle(gunSpec(GunModel(i)).round);
        return a;
    }();
    return t[size_t(std::clamp(int(m), 0, kGunModelCount - 1))];
}

GunStats gunStats(GunModel m)
{
    const GunSpec& g = gunSpec(m);
    GunStats s{};
    if (m == GunModel::None)
        return s;
    auto clamp01 = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    const float energy = 0.5f * g.round.massKg * g.round.muzzleSpeed * g.round.muzzleSpeed * float(g.pellets);
    // Log scales: a .22 to a .50 BMG spans 140 J to 15,000 J.
    s.damage = g.lessLethal ? 0.08f : clamp01((std::log10(std::max(energy, 10.0f)) - 2.0f) / 2.3f);
    s.accuracy = clamp01(1.0f - std::log2(1.0f + g.spreadAimed) / 2.4f);
    s.handling = clamp01(1.0f - (g.aimUpSeconds - 0.15f) / 0.9f - g.massKg * 0.02f);
    const float reach = g.round.bc * g.round.muzzleSpeed / (g.round.model == DragModel::G7 ? 60.0f : 120.0f);
    s.range = clamp01(reach);
    s.fireRate = clamp01(g.roundsPerMinute / 1100.0f);
    return s;
}

} // namespace sandbox::combat
