#include "GunHandling.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sandbox::combat {

namespace {

constexpr float kPi = 3.14159265358979f;

// gun mass, ejecta, charge, gas speed, bore height, inertia, stiffness, camera share, aim-up, sway, pattern, drift, seed
// Masses: a loaded compact 9 mm pistol ~0.8 kg, a compact SMG ~3 kg, a loaded AK ~3.8 kg,
// a pump 12-gauge ~3.4 kg, a scoped bolt .30-06 ~4 kg. Charges: 9 mm ~0.39 g (6 gr),
// 7.62x39 ~1.6 g, 12-gauge 00 buck ~1.8 g under a ~4 g wad, .30-06 ~3.6 g.
// Inertia and stiffness are set so one shot flips the muzzle about as far as
// slow-motion footage shows: a compact pistol ~5 degrees, an AK ~2.5, a pump
// 12-gauge ~8, a .30-06 ~6, a heavy compact SMG ~1.5.
const GunHandling kNone{0, 0, 0, 1.5f, 0, 1, 3, 0, 0.3f, 1.0f, 0, 0, 0};
const std::array<GunHandling, kWeaponCount> kHandling = {{
    kNone, // Fists
    kNone, // Knife
    kNone, // Bat
    {0.80f, 0.0f, 0.00039f, 1.5f, 0.035f, 0.029f, 2.8f, 0.48f, 0.22f, 1.25f, 0.25f, 0.0f, 0x51a7u},   // Pistol
    {3.00f, 0.0f, 0.00039f, 1.5f, 0.030f, 0.086f, 3.0f, 0.70f, 0.28f, 1.00f, 0.45f, -0.08f, 0x0e2du}, // Smg
    {3.80f, 0.0f, 0.00160f, 1.75f, 0.045f, 0.206f, 2.5f, 0.50f, 0.38f, 0.80f, 0.35f, 0.15f, 0xa4c7u}, // Rifle
    {3.40f, 0.004f, 0.0018f, 1.5f, 0.050f, 0.1625f, 2.2f, 0.60f, 0.34f, 0.90f, 0.40f, 0.0f, 0x7731u}, // Shotgun
    {4.00f, 0.0f, 0.00360f, 1.75f, 0.045f, 0.176f, 2.2f, 0.55f, 0.50f, 0.75f, 0.20f, 0.0f, 0x30a6u},  // HuntingRifle
    {0, 0, 0, 1.5f, 0, 1, 3, 0, 0.45f, 1.10f, 0, 0, 0},                                                // Bow
    kNone, // Grenade
    kNone, // Sticky
    {0, 0, 0, 1.5f, 0, 1, 3, 0, 0.70f, 1.30f, 0, 0, 0}, // Rocket (recoilless: the back-blast carries it)
}};

bool fliesBullets(WeaponId id)
{
    return id == WeaponId::Pistol || id == WeaponId::Smg || id == WeaponId::Rifle || id == WeaponId::Shotgun ||
           id == WeaponId::HuntingRifle;
}

// A smooth, repeatable wiggle: the same numbers every time for one seed.
float wave(uint32_t seed, float x)
{
    const float a = float(seed & 0xffu) / 255.0f * 2.0f * kPi;
    const float b = float((seed >> 8) & 0xffu) / 255.0f * 2.0f * kPi;
    return 0.6f * std::sin(x * 0.75f + a) + 0.4f * std::sin(x * 1.9f + b);
}

} // namespace

const GunHandling& handlingOf(WeaponId id) { return kHandling[size_t(std::clamp(int(id), 0, kWeaponCount - 1))]; }

float recoilImpulse(WeaponId id)
{
    if (!fliesBullets(id))
        return 0.0f;
    const GunHandling& g = handlingOf(id);
    const RoundSpec& r = roundOf(id);
    const float v = r.muzzleSpeed;
    const float projectiles = r.massKg * float(std::max(1, weaponInfo(id).pellets)) + g.ejectaKg;
    return projectiles * v + g.chargeKg * g.gasSpeed * v;
}

float freeRecoilSpeed(WeaponId id)
{
    const GunHandling& g = handlingOf(id);
    return g.gunMassKg > 0.0f ? recoilImpulse(id) / g.gunMassKg : 0.0f;
}

float freeRecoilEnergy(WeaponId id)
{
    const GunHandling& g = handlingOf(id);
    const float j = recoilImpulse(id);
    return g.gunMassKg > 0.0f ? j * j / (2.0f * g.gunMassKg) : 0.0f;
}

float flipRate(WeaponId id)
{
    const GunHandling& g = handlingOf(id);
    return recoilImpulse(id) * g.boreHeightM / std::max(g.inertia, 1e-4f);
}

float flipPeakDegrees(WeaponId id)
{
    // Simulated rather than the closed form, so it matches what RecoilSpring does.
    const GunHandling& g = handlingOf(id);
    RecoilSpring s;
    s.kick({flipRate(id), 0.0f});
    float peak = 0.0f;
    for (int i = 0; i < 240; ++i) {
        s.step(1.0f / 240.0f, g.stiffnessHz);
        peak = std::max(peak, s.angle.x);
    }
    return peak * 180.0f / kPi;
}

float patternYaw(WeaponId id, int shot)
{
    const GunHandling& g = handlingOf(id);
    // The first round goes where it's aimed; the push builds over the next few.
    const float build = std::min(1.0f, float(shot) / 3.0f);
    return g.patternDegrees * build * wave(g.patternSeed, float(shot)) + g.patternDrift * float(std::min(shot, 12));
}

namespace {

GunHandling fromSpec(const GunSpec& g)
{
    return GunHandling{g.massKg,         g.ejectaKg,     g.chargeKg,       g.gasSpeed,
                       g.boreHeightM,    g.inertia,      g.stiffnessHz,    g.cameraShare,
                       g.aimUpSeconds,   g.swayScale,    g.patternDegrees, g.patternDrift,
                       g.patternSeed};
}

std::array<GunHandling, kGunModelCount> buildModels()
{
    std::array<GunHandling, kGunModelCount> t{};
    for (int i = 0; i < kGunModelCount; ++i)
        t[size_t(i)] = fromSpec(gunSpec(GunModel(i)));
    return t;
}

} // namespace

const GunHandling& handlingOf(GunModel m)
{
    static const std::array<GunHandling, kGunModelCount> t = buildModels();
    return t[size_t(std::clamp(int(m), 0, kGunModelCount - 1))];
}

float recoilImpulse(GunModel m)
{
    if (m == GunModel::None)
        return 0.0f;
    const GunSpec& gs = gunSpec(m);
    const GunHandling& g = handlingOf(m);
    const float v = gs.round.muzzleSpeed;
    const float projectiles = gs.round.massKg * float(std::max(1, gs.pellets)) + g.ejectaKg;
    return projectiles * v + g.chargeKg * g.gasSpeed * v;
}

float freeRecoilEnergy(GunModel m)
{
    const GunHandling& g = handlingOf(m);
    const float j = recoilImpulse(m);
    return g.gunMassKg > 0.0f ? j * j / (2.0f * g.gunMassKg) : 0.0f;
}

float flipRate(GunModel m)
{
    const GunHandling& g = handlingOf(m);
    return recoilImpulse(m) * g.boreHeightM / std::max(g.inertia, 1e-4f);
}

float flipPeakDegrees(GunModel m)
{
    const GunHandling& g = handlingOf(m);
    RecoilSpring s;
    s.kick({flipRate(m), 0.0f});
    float peak = 0.0f;
    for (int i = 0; i < 240; ++i) {
        s.step(1.0f / 240.0f, g.stiffnessHz);
        peak = std::max(peak, s.angle.x);
    }
    return peak * 180.0f / kPi;
}

float patternYaw(GunModel m, int shot)
{
    const GunHandling& g = handlingOf(m);
    const float build = std::min(1.0f, float(shot) / 3.0f);
    return g.patternDegrees * build * wave(g.patternSeed, float(shot)) + g.patternDrift * float(std::min(shot, 12));
}

void RecoilSpring::step(float dt, float stiffnessHz, float damping)
{
    const float w = 2.0f * kPi * std::max(stiffnessHz, 0.1f);
    // Semi-implicit Euler in small slices: stable for any frame step.
    const int n = std::max(1, int(std::ceil(dt * w / 0.25f)));
    const float h = dt / float(n);
    for (int i = 0; i < n; ++i) {
        rate += (-w * w * angle - 2.0f * damping * w * rate) * h;
        angle += rate * h;
    }
}

float heartRate(float stamina01, float stress01)
{
    // ~70 bpm at rest; a sprint takes it toward 150, fear adds on top (adrenaline).
    return 68.0f + 80.0f * (1.0f - std::clamp(stamina01, 0.0f, 1.0f)) + 50.0f * std::clamp(stress01, 0.0f, 1.0f);
}

glm::vec2 breathingSway(const SwayInput& in, float& breathPhase, float& heartPhase, float dt)
{
    const float tired = 1.0f - std::clamp(in.stamina01, 0.0f, 1.0f);
    const float stress = std::clamp(in.stress01, 0.0f, 1.0f);
    // Breathing: ~15 breaths a minute at rest, ~40 blown. The chest lifts the
    // sights (mostly up and down, with a slow sideways figure).
    const float breathsPerSecond = 0.25f + 0.42f * tired + 0.12f * stress;
    breathPhase = std::fmod(breathPhase + dt * breathsPerSecond * 2.0f * kPi, 4.0f * kPi);
    const float breathDeg = in.scale * in.steady * (0.10f + 0.55f * tired + 0.18f * stress);
    glm::vec2 s(breathDeg * std::sin(breathPhase), 0.45f * breathDeg * std::sin(0.5f * breathPhase + 0.7f));
    // The pulse: a small jump with every beat (felt most when holding the breath).
    const float bpm = heartRate(in.stamina01, in.stress01);
    heartPhase = std::fmod(heartPhase + dt * bpm / 60.0f, 1.0f);
    const float beat = std::exp(-heartPhase * 14.0f) - std::exp(-heartPhase * 40.0f); // a quick rise and fall
    const float pulseDeg = in.scale * 0.05f * (bpm / 70.0f) * std::min(1.0f, 0.5f + in.steady);
    s.x += pulseDeg * beat * 2.2f;
    return s;
}

} // namespace sandbox::combat
