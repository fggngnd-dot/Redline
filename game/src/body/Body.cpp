#include "body/Body.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>
#include <sstream>
#include <utility>

namespace sandbox::body {

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float smooth(float a, float b, float x)
{
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

// How each substance behaves. Times in game hours.
struct SubstanceParams {
    float halfLife;     // exponential wear-off (0: linear, see `perHour`)
    float perHour;      // linear wear-off (alcohol: about a drink an hour)
    float addictive;    // dependence added per dose
    float floor;        // below this level the body counts as going without
    float onset;        // hours without before withdrawal starts
    float ramp;         // hours more until it's at its worst
    float decayPerDay;  // dependence lost per clean day (once withdrawal has started)
};
constexpr std::array<SubstanceParams, kSubstanceCount> kParams{{
    {2.0f, 0.0f, 0.05f, 0.20f, 3.0f, 10.0f, 0.12f},  // nicotine
    {0.0f, 0.9f, 0.02f, 0.30f, 6.0f, 18.0f, 0.08f},  // alcohol
    {1.0f, 0.0f, 0.10f, 0.15f, 4.0f, 12.0f, 0.07f},  // Rush
    {2.5f, 0.0f, 0.025f, 0.15f, 10.0f, 24.0f, 0.12f}, // Haze
    {4.0f, 0.0f, 0.06f, 0.20f, 8.0f, 16.0f, 0.07f},  // painkillers
}};

constexpr float kKcalPerKg = 2200.0f; // a game kilogram (real life: 7700 kcal)

struct HairStyle {
    const char* name;
    float cm;
};
const std::array<HairStyle, 8> kHair{{{"Shaved bald", 0.0f},
                                      {"Buzz cut", 0.6f},
                                      {"Crew cut", 2.0f},
                                      {"Skin fade", 3.0f},
                                      {"Pompadour", 7.0f},
                                      {"Mohawk", 6.0f},
                                      {"Shaggy", 12.0f},
                                      {"Long and loose", 25.0f}}};
const std::array<HairStyle, 6> kBeard{{{"Clean shaven", 0.0f},
                                       {"Stubble", 3.0f},
                                       {"Goatee", 10.0f},
                                       {"Short boxed beard", 12.0f},
                                       {"Mutton chops", 15.0f},
                                       {"Full beard", 30.0f}}};

} // namespace

const char* sicknessName(SicknessKind k)
{
    switch (k) {
    case SicknessKind::Cold: return "Cold";
    case SicknessKind::FoodPoisoning: return "Food poisoning";
    case SicknessKind::Hangover: return "Hangover";
    case SicknessKind::Infection: return "Infected wound";
    default: return "?";
    }
}

const char* injuryName(InjuryKind k)
{
    switch (k) {
    case InjuryKind::Bruising: return "Bruised";
    case InjuryKind::Bleeding: return "Bleeding";
    case InjuryKind::BrokenArm: return "Broken arm";
    case InjuryKind::BrokenLeg: return "Broken leg";
    case InjuryKind::BrokenRibs: return "Cracked ribs";
    case InjuryKind::Concussion: return "Concussion";
    case InjuryKind::LegWound: return "Wounded leg";
    default: return "?";
    }
}

const char* bodySpotName(BodySpot s)
{
    static const char* names[] = {"face", "neck", "chest", "back", "left arm", "right arm",
                                  "left hand", "right hand", "left leg", "right leg"};
    const int i = int(s);
    return i >= 0 && i < int(BodySpot::Count) ? names[i] : "?";
}

const std::vector<const char*>& hairStyles()
{
    static const std::vector<const char*> v = [] {
        std::vector<const char*> r;
        for (const HairStyle& h : kHair)
            r.push_back(h.name);
        return r;
    }();
    return v;
}

const std::vector<const char*>& beardStyles()
{
    static const std::vector<const char*> v = [] {
        std::vector<const char*> r;
        for (const HairStyle& h : kBeard)
            r.push_back(h.name);
        return r;
    }();
    return v;
}

const std::vector<const char*>& tattooDesigns()
{
    static const std::vector<const char*> v{"Shy Town skyline", "Lake Kaskaw anchor", "Rose and dagger",
                                            "Skull with dice", "\"MOM\" heart",   "Koi fish",
                                            "Barbed wire band", "Grubs bear cub", "Red six-point star"};
    return v;
}

Body::Body(uint64_t seed) : m_rng(seed ? seed : 1) {}

float Body::random()
{
    // splitmix64
    uint64_t z = (m_rng += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return float(z >> 40) / float(1ull << 24);
}

void Body::say(const std::string& s)
{
    if (!s.empty())
        m_messages.push_back(s);
}

std::vector<std::string> Body::takeMessages() { return std::exchange(m_messages, {}); }

float Body::takeHealthChange() { return std::exchange(m_healthChange, 0.0f); }

std::string Body::takeCollapse() { return std::exchange(m_collapse, {}); }

bool Body::has(InjuryKind k) const
{
    for (const Injury& i : m_injuries)
        if (i.kind == k)
            return true;
    return false;
}

float Body::injuryAmount(InjuryKind k) const
{
    float worst = 0.0f;
    for (const Injury& i : m_injuries)
        if (i.kind == k)
            worst = std::max(worst, i.severity * (1.0f - i.healed) * (i.treated ? 0.6f : 1.0f));
    return worst;
}

float Body::withdrawal(Substance s) const
{
    const SubstanceState& st = m_sub[size_t(int(s))];
    const SubstanceParams& p = kParams[size_t(int(s))];
    if (st.dependence < 0.12f || st.level > p.floor)
        return 0.0f;
    float w = st.dependence * smooth(p.onset, p.onset + p.ramp, st.clean);
    if (s == Substance::Nicotine && m_patch > 0.0f)
        w *= 0.3f;
    if (s != Substance::Nicotine && m_support > 0.0f)
        w *= 0.6f;
    if (m_boosted > 0.0f)
        w *= 0.2f;
    return w;
}

float Body::bodyFat() const { return clamp01((m_weight - 62.0f - 18.0f * m_fitness) / 55.0f); }

std::string Body::clockText() const
{
    const double h = std::fmod(m_clock, 24.0);
    char buf[48];
    std::snprintf(buf, sizeof buf, "Day %d, %02d:%02d", day(), int(h), int(std::fmod(h * 60.0, 60.0)));
    return buf;
}

const char* Body::mood() const
{
    if (m_stress > 85.0f) return "Panicking";
    if (m_stress > 60.0f) return "Stressed";
    if (m_stress > 35.0f) return "Uneasy";
    return "Calm";
}

void Body::clampAll()
{
    for (float& c : m_core)
        c = std::clamp(c, 0.0f, 100.0f);
    m_stress = std::clamp(m_stress, 0.0f, 100.0f);
    m_weight = std::clamp(m_weight, 48.0f, 170.0f);
    m_fitness = clamp01(m_fitness);
    m_focus = std::clamp(m_focus, 0.0f, 100.0f);
    for (SubstanceState& s : m_sub) {
        s.level = std::max(0.0f, s.level);
        s.dependence = clamp01(s.dependence);
    }
    for (float& s : m_sick)
        s = clamp01(s);
}

// ---------------------------------------------------------------------------
// Time passing

void Body::step(const Activity& a, float dt)
{
    m_realTime += dt;
    const Effects fx = effects();

    // Real-time bars: stamina while sprinting, focus while aiming.
    const float staminaCore = core(Core::Stamina) / 100.0f, focusCore = core(Core::Focus) / 100.0f;
    if (a.sprinting && a.speed > 4.0f && !a.inCar) {
        float drain = 10.0f * (1.3f - 0.6f * m_fitness);
        if (has(InjuryKind::BrokenRibs))
            drain *= 1.5f;
        if (m_boosted > 0.0f)
            drain *= 0.2f;
        m_stamina -= drain * dt;
        m_core[size_t(Core::Stamina)] -= 0.02f * dt;
        m_fitness += 0.00025f * dt * (1.0f - m_fitness);
        m_exercisedToday = 0.0f;
    } else {
        float regen = 14.0f * (0.2f + 0.8f * staminaCore);
        if (level(Substance::Rush) > 0.3f)
            regen *= 2.0f;
        if (m_boosted > 0.0f)
            regen *= 3.0f;
        m_stamina += regen * dt;
        if (a.speed > 3.0f && !a.inCar)
            m_fitness += 0.00006f * dt * (1.0f - m_fitness);
    }
    m_stamina = std::clamp(m_stamina, 0.0f, fx.staminaMax);
    if (m_stamina <= 0.0f && !m_winded) {
        m_winded = true;
        say("You're winded. Catch your breath.");
    }
    if (m_winded && m_stamina > 25.0f)
        m_winded = false;
    if (a.aiming)
        m_focus -= (m_boosted > 0.0f ? 1.0f : 5.0f) * dt;
    else
        m_focus += 10.0f * (0.2f + 0.8f * focusCore) * dt;
    m_focus = std::clamp(m_focus, 0.0f, 100.0f);

    // Burning calories by moving (a game kilogram is 2200 kcal).
    if (!a.inCar && a.speed > 0.5f) {
        const float kcalPerSecond = a.speed * (a.sprinting ? 0.11f : 0.06f) * (m_weight / 80.0f);
        m_weight -= kcalPerSecond * dt / kKcalPerKg;
    }

    // Stress from violence: firing, and every new wanted star.
    if (a.firedShot && m_realTime - m_lastShotStress > 4.0f) {
        m_stress += 3.0f;
        m_lastShotStress = m_realTime;
    }
    if (a.wantedStars > m_lastStars)
        m_stress += 8.0f * float(a.wantedStars - m_lastStars);
    m_lastStars = a.wantedStars;

    // Health: starving drains it (down to a quarter), bleeding drains it all the way.
    const float bleed = injuryAmount(InjuryKind::Bleeding);
    for (const Injury& i : m_injuries)
        if (i.kind == InjuryKind::Bleeding && !i.treated)
            m_healthChange -= i.severity * (1.0f - i.healed) * 0.35f * resilience.bleedRate * dt;
    (void)bleed;
    if (core(Core::Health) < 1.0f && m_boosted <= 0.0f)
        m_healthChange -= 0.12f * dt;

    // Timers in real seconds.
    if (m_retch > 0.0f)
        m_retch -= dt;
    if (m_hueTime > 0.0f)
        m_hueTime -= dt;
    if (m_passedOut > 0.0f)
        m_passedOut -= dt;

    gameHours(a, dt / kSecondsPerGameHour, false);
}

void Body::passTime(float hours, bool asleep)
{
    Activity idle;
    const float slice = 0.25f;
    while (hours > 1e-4f) {
        const float h = std::min(slice, hours);
        gameHours(idle, h, asleep);
        // Bleeding goes on while time passes (sleep refuses to start if it's bad).
        for (const Injury& i : m_injuries)
            if (i.kind == InjuryKind::Bleeding && !i.treated)
                m_healthChange -= i.severity * (1.0f - i.healed) * 0.35f * resilience.bleedRate * h * kSecondsPerGameHour * 0.1f;
        hours -= h;
    }
    m_stamina = std::min(m_stamina, effects().staminaMax);
}

void Body::gameHours(const Activity& a, float h, bool asleep)
{
    if (h <= 0.0f)
        return;
    m_clock += double(h);
    m_awake = asleep ? std::max(0.0f, m_awake - h * 3.0f) : m_awake + h;
    const bool fortified = m_boosted > 0.0f;

    // --- Substances wear off ---
    float withdrawalSum = 0.0f;
    for (int i = 0; i < kSubstanceCount; ++i) {
        SubstanceState& s = m_sub[size_t(i)];
        const SubstanceParams& p = kParams[size_t(i)];
        const float before = s.level;
        if (p.halfLife > 0.0f)
            s.level *= std::exp2(-h / p.halfLife);
        else
            s.level = std::max(0.0f, s.level - p.perHour * h);
        if (Substance(i) == Substance::Nicotine && m_patch > 0.0f)
            s.level = std::max(s.level, p.floor + 0.05f); // the patch keeps a little in you (no new dependence)
        if (s.level > p.floor && !(Substance(i) == Substance::Nicotine && m_patch > 0.0f))
            s.clean = 0.0f;
        else
            s.clean += h;
        // Hangovers, and the Rush crash.
        if (Substance(i) == Substance::Alcohol && before >= 0.5f && s.level < 0.5f && s.peak >= 4.0f) {
            m_sick[size_t(SicknessKind::Hangover)] = std::max(m_sick[size_t(SicknessKind::Hangover)], clamp01((s.peak - 2.0f) / 8.0f));
            say("Your head is pounding. Hangover.");
            s.peak = 0.0f;
        } else if (Substance(i) == Substance::Alcohol && s.level < 0.5f) {
            s.peak = 0.0f;
        }
        if (Substance(i) == Substance::Rush && before >= 0.3f && s.level < 0.3f && s.peak >= 0.8f) {
            m_core[size_t(Core::Focus)] -= 20.0f;
            m_stress += 10.0f;
            say("The Rush wears off. Everything crashes.");
            s.peak = 0.0f;
        }
        // Clean long enough for withdrawal to start: the habit fades (faster with help).
        if (s.clean > p.onset && s.dependence > 0.0f) {
            float rate = p.decayPerDay / 24.0f;
            if (Substance(i) != Substance::Nicotine && m_support > 0.0f)
                rate *= 2.0f;
            if (Substance(i) == Substance::Nicotine && m_patch > 0.0f)
                rate *= 1.5f;
            s.dependence -= rate * h;
            if (s.dependence < 0.12f && s.dependence + rate * h >= 0.12f)
                say(std::string("You're over the worst of it. The ") + substanceName(Substance(i)) + " habit is broken.");
        }
        const float w = withdrawal(Substance(i));
        withdrawalSum += w;
        if (w > 0.2f && !asleep) {
            s.nextCraving -= h;
            if (s.nextCraving <= 0.0f) {
                say(cravingLine(Substance(i)));
                s.nextCraving = 1.5f + 1.5f * random();
            }
        }
    }

    // --- Cores drain (or fill, asleep) ---
    if (!fortified) {
        if (asleep) {
            m_core[size_t(Core::Focus)] += 14.0f * h;
            m_core[size_t(Core::Stamina)] += 9.0f * h;
            m_core[size_t(Core::Health)] -= 1.5f * h;
        } else {
            float healthDrain = 5.0f + 4.0f * std::min(level(Substance::Haze), 2.0f); // the munchies
            if (m_weight < 60.0f)
                healthDrain += 2.0f;
            m_core[size_t(Core::Health)] -= healthDrain * h;
            m_core[size_t(Core::Stamina)] -= 4.0f * h;
            float focusDrain = 4.0f + withdrawalSum * 6.0f + 3.0f * m_sick[size_t(SicknessKind::Hangover)];
            if (m_awake > 16.0f)
                focusDrain += 4.0f;
            if (m_stress > 60.0f)
                focusDrain += 3.0f;
            focusDrain += 4.0f * injuryAmount(InjuryKind::Concussion);
            m_core[size_t(Core::Focus)] -= focusDrain * h;
        }
        m_core[size_t(Core::Health)] -= 3.0f * m_sick[size_t(SicknessKind::Infection)] * h;
        m_core[size_t(Core::Health)] -= 2.0f * m_sick[size_t(SicknessKind::FoodPoisoning)] * h;
    }

    // --- Weight: resting burn ---
    m_weight -= (1900.0f + 800.0f * m_fitness) / 24.0f * h / kKcalPerKg;
    m_exercisedToday += h;
    if (m_exercisedToday > 36.0f)
        m_fitness -= 0.0006f * h; // out of shape slowly

    // --- Sickness ---
    const float sleepBonus = asleep ? 2.0f : 1.0f;
    {
        float& cold = m_sick[size_t(SicknessKind::Cold)];
        if (cold <= 0.0f && !fortified) {
            float chance = 0.002f;
            if (core(Core::Focus) < 20.0f) chance += 0.01f;
            if (m_stress > 70.0f) chance += 0.006f;
            if (m_awake > 24.0f) chance += 0.01f;
            if (random() < chance * h) {
                cold = 0.6f + 0.3f * random();
                say("Your throat's scratchy and your nose is running. You've caught a cold.");
            }
        }
        cold -= 0.014f * h * sleepBonus * (m_coldMeds > 0.0f ? 2.0f : 1.0f);
        if (cold > 0.2f && !asleep) {
            m_nextSneeze -= h;
            if (m_nextSneeze <= 0.0f) {
                say(random() < 0.5f ? "Achoo!" : "You cough until your eyes water.");
                m_nextSneeze = 0.8f + random();
            }
        }
        float& food = m_sick[size_t(SicknessKind::FoodPoisoning)];
        if (food > 0.0f) {
            food -= 0.06f * h * sleepBonus;
            if (!asleep) {
                m_nextRetch -= h;
                if (m_nextRetch <= 0.0f && food > 0.15f) {
                    m_retch = 2.6f;
                    m_core[size_t(Core::Health)] -= 6.0f;
                    m_core[size_t(Core::Stamina)] -= 8.0f;
                    say("Your stomach lurches. You double over and throw up.");
                    m_nextRetch = 1.0f + random();
                }
            }
            if (food <= 0.0f)
                say("Your stomach has settled.");
        }
        m_sick[size_t(SicknessKind::Hangover)] -= 0.1f * h * sleepBonus;
        float& infection = m_sick[size_t(SicknessKind::Infection)];
        if (infection > 0.0f) {
            infection -= 0.03f * h * sleepBonus;
            if (infection <= 0.0f)
                say("The fever's broken. The wound is clean.");
        }
        for (float& s : m_sick)
            s = std::max(0.0f, s);
    }

    // --- Injuries heal ---
    {
        const float rate = (0.5f + 0.5f * core(Core::Health) / 100.0f) * (asleep ? 2.5f : 1.0f) * (fortified ? 3.0f : 1.0f);
        for (Injury& i : m_injuries) {
            float perHour = 0.0f;
            switch (i.kind) {
            case InjuryKind::Bruising: perHour = i.treated ? 0.2f : 0.12f; break;
            case InjuryKind::Bleeding:
                if (!i.treated) {
                    i.severity -= 0.25f * h * rate; // it clots
                    if (i.severity < 0.08f) {
                        i.severity = 0.3f;
                        i.treated = true; // a scab: it heals from here
                    }
                }
                perHour = i.treated ? 0.12f : 0.0f;
                break;
            case InjuryKind::BrokenArm:
            case InjuryKind::BrokenLeg:
            case InjuryKind::BrokenRibs: perHour = i.treated ? 1.0f / 36.0f : 1.0f / 120.0f; break;
            case InjuryKind::Concussion: perHour = 1.0f / 12.0f; break;
            // A flesh wound in the leg: ~2 days dressed, ~4 left alone.
            case InjuryKind::LegWound: perHour = i.treated ? 1.0f / 48.0f : 1.0f / 96.0f; break;
            default: break;
            }
            i.healed += perHour * h * rate;
        }
        for (auto it = m_injuries.begin(); it != m_injuries.end();) {
            if (it->healed >= 1.0f) {
                if (it->kind != InjuryKind::Bruising && it->kind != InjuryKind::Bleeding)
                    say(std::string("Your ") + (it->kind == InjuryKind::BrokenRibs ? "ribs have" : it->kind == InjuryKind::Concussion ? "head has" : (std::string(injuryName(it->kind)).substr(7) + " has").c_str()) + " healed.");
                it = m_injuries.erase(it);
            } else {
                ++it;
            }
        }
    }

    // --- Stress ---
    {
        float drift = (15.0f - m_stress) * 0.2f; // back toward calm, slowly
        drift = std::clamp(drift, -3.0f, 3.0f);
        if (asleep)
            drift -= 4.0f;
        if (m_awake > 18.0f)
            drift += 3.0f;
        drift += 5.0f * float(a.wantedStars);
        drift += 10.0f * withdrawalSum;
        for (const Injury& i : m_injuries)
            if (i.kind != InjuryKind::Bruising && !i.treated)
                drift += 2.0f;
        for (float s : m_sick)
            drift += 2.0f * s;
        if (level(Substance::Nicotine) > 0.3f && m_patch <= 0.0f)
            drift -= 4.0f;
        drift -= 10.0f * std::min(level(Substance::Haze), 2.0f);
        if (level(Substance::Alcohol) > 1.0f)
            drift -= 3.0f;
        if (m_music > 0.0f)
            drift -= 8.0f;
        if (fortified)
            drift -= 10.0f;
        m_stress += drift * h;
    }

    // --- Grooming ---
    m_groom.hairCm += 0.6f / 24.0f * h;
    m_groom.beardMm += 2.5f / 24.0f * h;
    if (m_groom.beardStyle == 0 && m_groom.beardMm > 2.0f)
        m_groom.beardStyle = 1; // a clean shave grows into stubble

    // --- Timers ---
    auto tick = [h](float& t) { t = std::max(0.0f, t - h); };
    tick(m_coldMeds);
    if (m_patch > 0.0f) {
        tick(m_patch);
        if (m_patch <= 0.0f)
            say("Your nicotine patch has run out.");
    }
    tick(m_support);
    tick(m_music);
    if (m_boosted > 0.0f) {
        tick(m_boosted);
        if (m_boosted <= 0.0f)
            say("Vial No. 9's glow fades. You feel ordinary again.");
    }
    clampAll();
}

// ---------------------------------------------------------------------------
// What the body does to the game

Effects Body::effects() const
{
    Effects e;
    const float alcohol = level(Substance::Alcohol), rush = level(Substance::Rush), haze = level(Substance::Haze);
    const float pills = level(Substance::Painkillers);
    const float tolerance = 1.0f - 0.5f * dependence(Substance::Alcohol);
    const float drunk = alcohol * tolerance;
    float withdrawalSum = 0.0f;
    for (int i = 0; i < kSubstanceCount; ++i)
        withdrawalSum += withdrawal(Substance(i));
    withdrawalSum = std::min(withdrawalSum, 1.5f);
    const float cold = sickness(SicknessKind::Cold) * (m_coldMeds > 0.0f ? 0.5f : 1.0f);
    const float poisoned = sickness(SicknessKind::FoodPoisoning), hangover = sickness(SicknessKind::Hangover);
    const float infection = sickness(SicknessKind::Infection);
    const float overweight = clamp01((m_weight - 92.0f) / 40.0f);
    const bool fortified = m_boosted > 0.0f;

    // --- Movement ---
    e.moveSpeed = (0.92f + 0.16f * m_fitness) * (1.0f - 0.15f * overweight);
    if (rush > 0.3f) e.moveSpeed *= 1.08f;
    if (haze > 0.5f) e.moveSpeed *= 0.95f;
    if (fortified) e.moveSpeed *= 1.1f;
    for (const Injury& i : m_injuries)
        if (i.kind == InjuryKind::BrokenLeg || i.kind == InjuryKind::LegWound) {
            // A wound limps less than a break, and eases off as it heals (stiff right to the end).
            const float base = i.kind == InjuryKind::LegWound ? 0.7f * std::sqrt(std::max(0.0f, 1.0f - i.healed)) : 1.0f - i.healed;
            const float l = i.severity * base * (i.treated ? 0.7f : 1.0f) * (pills > 0.4f ? 0.5f : 1.0f);
            if (l > e.limp) {
                e.limp = l;
                e.limpLeft = i.left;
            }
        }
    e.limp = std::max(e.limp, 0.25f * injuryAmount(InjuryKind::Bruising));
    e.moveSpeed *= 1.0f - 0.45f * e.limp;
    if (e.limp > 0.4f) e.canSprint = false;
    if (e.limp > 0.3f) e.canJump = false;
    if (m_winded) e.canSprint = false;
    e.stagger = clamp01((drunk - 2.5f) / 5.0f);
    e.frozen = m_retch > 0.0f || m_passedOut > 0.0f;

    // --- Aim ---
    e.swayDegrees = 0.15f + (1.0f - m_focus / 100.0f) * 1.0f + drunk * 0.25f + haze * 0.4f;
    const float arm = injuryAmount(InjuryKind::BrokenArm);
    e.swayDegrees += 1.2f * arm;
    e.extraSpread = 1.5f * arm + 0.3f * drunk;
    e.shake = withdrawalSum * 1.2f + std::max(0.0f, m_stress - 55.0f) / 45.0f * 0.8f + rush * 0.2f + cold * 0.1f;
    if (fortified) {
        e.swayDegrees *= 0.3f;
        e.shake *= 0.2f;
        e.extraSpread *= 0.3f;
    }

    // --- Health and stamina ---
    e.healthRegen = (0.3f + 0.7f * core(Core::Health) / 100.0f) * (fortified ? 3.0f : 1.0f);
    e.staminaMax = 60.0f + 60.0f * m_fitness - 30.0f * overweight - 35.0f * injuryAmount(InjuryKind::BrokenRibs) -
                   15.0f * cold - 25.0f * poisoned - 10.0f * hangover - 15.0f * infection;
    if (m_stress > 85.0f) e.staminaMax -= 10.0f;
    if (fortified) e.staminaMax += 40.0f;
    e.staminaMax = std::clamp(e.staminaMax, 25.0f, 160.0f);

    // --- Screen ---
    e.blur = clamp01(smooth(1.5f, 8.0f, drunk) * 0.6f + withdrawalSum * 0.3f + 0.35f * injuryAmount(InjuryKind::Concussion) +
                     0.15f * hangover + 0.1f * smooth(0.3f, 2.0f, pills) + 0.05f * cold + 0.1f * poisoned + 0.1f * infection +
                     (core(Core::Focus) < 10.0f ? 0.15f : 0.0f));
    e.doubleVision = clamp01((drunk - 4.0f) / 6.0f) * 0.7f;
    e.wobble = clamp01(drunk / 9.0f + haze * 0.2f + (m_hueTime > 0.0f ? 0.4f : 0.0f));
    e.vignette = clamp01(0.1f * hangover + (m_stamina < 5.0f ? 0.25f : 0.0f) + (m_stress > 85.0f ? 0.25f : 0.0f) +
                         0.2f * withdrawalSum);
    e.desaturate = clamp01(0.3f * withdrawalSum + 0.2f * (cold + poisoned + infection) + 0.15f * hangover);
    if (rush > 0.3f)
        e.desaturate -= 0.25f * std::min(rush, 1.5f); // colours pop
    if (fortified)
        e.desaturate -= 0.2f;
    e.hueShift = clamp01(0.12f * haze + (m_hueTime > 0.0f ? std::min(1.0f, m_hueTime / 20.0f) * 0.6f : 0.0f));
    if (poisoned > 0.2f || m_retch > 0.0f) {
        e.tint = {0.86f, 1.0f, 0.78f};
        e.tintAmount = clamp01(poisoned * 0.6f + (m_retch > 0.0f ? 0.5f : 0.0f));
    } else if (fortified) {
        e.tint = {1.0f, 0.93f, 0.74f};
        e.tintAmount = 0.35f;
    } else if (pills > 1.0f) {
        e.tint = {0.92f, 0.95f, 1.05f};
        e.tintAmount = 0.3f;
    }
    e.pulse = clamp01(injuryAmount(InjuryKind::Bleeding) * 1.2f + (m_stress > 85.0f ? 0.35f : 0.0f));
    if (m_passedOut > 0.0f)
        e.blackout = clamp01(m_passedOut / 2.0f);
    return e;
}

std::vector<Status> Body::statuses() const
{
    std::vector<Status> out;
    auto add = [&](std::string t, int sev) { out.push_back({std::move(t), sev}); };
    if (m_boosted > 0.0f) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "Fortified by Vial No. 9 (%.0f h)", double(m_boosted));
        add(buf, 0);
    }
    for (const Injury& i : m_injuries) {
        if (i.kind == InjuryKind::Bleeding) {
            if (!i.treated)
                add(i.severity > 0.5f ? "Bleeding badly" : "Bleeding", i.severity > 0.5f ? 3 : 2);
            continue;
        }
        std::string name = injuryName(i.kind);
        if (i.kind == InjuryKind::BrokenArm || i.kind == InjuryKind::BrokenLeg)
            name = std::string("Broken ") + (i.left ? "left " : "right ") + (i.kind == InjuryKind::BrokenArm ? "arm" : "leg");
        char buf[96];
        std::snprintf(buf, sizeof buf, "%s%s (%d%% healed)", name.c_str(), i.treated ? ", treated" : "", int(i.healed * 100.0f));
        add(buf, i.kind == InjuryKind::Bruising ? 1 : 2);
    }
    const float alcohol = level(Substance::Alcohol);
    if (alcohol > 6.0f) add("Wasted drunk", 3);
    else if (alcohol > 3.0f) add("Drunk", 2);
    else if (alcohol > 0.8f) add("Tipsy", 1);
    if (level(Substance::Rush) > 0.3f) add("High on Rush", 1);
    if (level(Substance::Haze) > 0.3f) add("Hazy", 1);
    if (level(Substance::Painkillers) > 0.4f) add("On painkillers", 1);
    for (int i = 0; i < kSubstanceCount; ++i) {
        const float w = withdrawal(Substance(i));
        if (w > 0.1f)
            add(std::string("Withdrawal: ") + substanceName(Substance(i)), w > 0.5f ? 3 : 2);
        else if (dependence(Substance(i)) > 0.4f)
            add(std::string("Hooked on ") + substanceName(Substance(i)), 1);
    }
    if (m_patch > 0.0f) add("Nicotine patch", 0);
    if (m_support > 0.0f) add("Support group: staying strong", 0);
    for (int i = 0; i < kSicknessCount; ++i)
        if (m_sick[size_t(i)] > 0.05f)
            add(sicknessName(SicknessKind(i)), m_sick[size_t(i)] > 0.5f ? 2 : 1);
    if (core(Core::Health) < 10.0f) add("Starving", 2);
    else if (core(Core::Health) < 30.0f) add("Hungry", 1);
    if (core(Core::Focus) < 10.0f || m_awake > 22.0f) add("Exhausted", 2);
    else if (core(Core::Focus) < 30.0f || m_awake > 17.0f) add("Tired", 1);
    if (m_winded) add("Winded", 1);
    if (m_stress > 35.0f) add(mood(), m_stress > 85.0f ? 3 : m_stress > 60.0f ? 2 : 1);
    if (m_weight > 100.0f) add("Overweight", 1);
    if (m_weight < 60.0f) add("Underweight", 1);
    std::stable_sort(out.begin(), out.end(), [](const Status& a, const Status& b) { return a.severity > b.severity; });
    return out;
}

// ---------------------------------------------------------------------------
// Things that happen to you

void Body::stock(ItemId id, int count) { m_pocket[size_t(int(id))] += std::max(count, 0); }

std::vector<ItemId> Body::pocketItems() const
{
    std::vector<ItemId> v;
    for (int i = 0; i < kItemCount; ++i)
        if (m_pocket[size_t(i)] > 0)
            v.push_back(ItemId(i));
    return v;
}

std::string Body::use(ItemId id, int option)
{
    const ItemInfo& info = itemInfo(id);
    if (info.kind == ItemKind::Pocket) {
        stock(id, info.pocketCount);
        return std::string("Bought ") + info.name + ". (I: your pocket, U: use)";
    }
    std::string extra;
    switch (id) {
    case ItemId::Workout:
        if (core(Core::Stamina) < 15.0f || m_winded)
            return "You're too drained to work out. Eat something first.";
        if (has(InjuryKind::BrokenLeg) || has(InjuryKind::BrokenArm))
            return "\"Not with that cast, champ.\" Heal up first.";
        passTime(1.0f, false);
        m_fitness += 0.05f * (1.0f - m_fitness) + 0.005f;
        m_exercisedToday = 0.0f;
        m_stamina = std::min(m_stamina, 20.0f);
        break;
    case ItemId::Meeting:
        passTime(1.0f, false);
        m_support = 24.0f;
        break;
    case ItemId::Therapy: passTime(1.0f, false); break;
    case ItemId::Rehab:
        passTime(72.0f, false);
        for (int i = 0; i < kSubstanceCount; ++i) {
            SubstanceState& s = m_sub[size_t(i)];
            s.level = 0.0f;
            s.dependence *= Substance(i) == Substance::Nicotine ? 0.5f : 0.15f;
            s.clean = 200.0f;
        }
        m_core = {80.0f, 80.0f, 80.0f};
        m_support = 72.0f;
        break;
    case ItemId::CatCafe: passTime(0.5f, false); break;
    case ItemId::Jukebox: m_music = 1.5f; break;
    case ItemId::Haircut: {
        const int style = std::clamp(option, 0, int(kHair.size()) - 1);
        if (kHair[size_t(style)].cm > m_groom.hairCm + 0.5f)
            return std::string("Your hair's too short for a ") + kHair[size_t(style)].name + ". Grow it out first.";
        m_groom.hairStyle = style;
        m_groom.hairCm = kHair[size_t(style)].cm;
        extra = std::string(" (") + kHair[size_t(style)].name + ")";
        break;
    }
    case ItemId::BeardTrim: {
        const int style = std::clamp(option, 1, int(kBeard.size()) - 1);
        if (kBeard[size_t(style)].cm > m_groom.beardMm + 0.5f) {
            char buf[128];
            std::snprintf(buf, sizeof buf, "Not enough beard for %s yet (%.0f of %.0f mm).", kBeard[size_t(style)].name,
                          double(m_groom.beardMm), double(kBeard[size_t(style)].cm));
            return buf;
        }
        m_groom.beardStyle = style;
        m_groom.beardMm = kBeard[size_t(style)].cm;
        extra = std::string(" (") + kBeard[size_t(style)].name + ")";
        break;
    }
    case ItemId::Shave:
        m_groom.beardMm = 0.0f;
        m_groom.beardStyle = 0;
        break;
    case ItemId::Tattoo: {
        static const BodySpot order[] = {BodySpot::RightArm, BodySpot::LeftArm, BodySpot::Chest, BodySpot::Back,
                                         BodySpot::Neck, BodySpot::RightHand, BodySpot::LeftHand, BodySpot::LeftLeg,
                                         BodySpot::RightLeg};
        BodySpot spot = BodySpot::Count;
        for (BodySpot s : order) {
            bool taken = false;
            for (const Tattoo& t : m_groom.tattoos)
                taken |= t.spot == s;
            if (!taken) {
                spot = s;
                break;
            }
        }
        const int design = std::clamp(option, 0, int(tattooDesigns().size()) - 1);
        if (spot == BodySpot::Count) {
            // Out of skin: the oldest one is lasered off and the new one goes there, on the spot.
            Tattoo& old = m_groom.tattoos.front();
            const char* was = tattooDesigns()[size_t(std::clamp(old.design, 0, int(tattooDesigns().size()) - 1))];
            spot = old.spot;
            m_groom.tattoos.erase(m_groom.tattoos.begin());
            m_groom.tattoos.push_back({spot, design});
            extra = std::string(": ") + tattooDesigns()[size_t(design)] + " on your " + bodySpotName(spot) + ", over the old " + was;
            break;
        }
        m_groom.tattoos.push_back({spot, design});
        extra = std::string(": ") + tattooDesigns()[size_t(design)] + " on your " + bodySpotName(spot);
        break;
    }
    case ItemId::TattooRemoval: {
        const BodySpot spot = BodySpot(std::clamp(option, 0, int(BodySpot::Count) - 1));
        if (!removeTattoo(spot))
            return std::string("No tattoo on your ") + bodySpotName(spot) + ".";
        return std::string("Tattoo off your ") + bodySpotName(spot) + ". Clean skin.";
    }
    case ItemId::HospitalCare: return treat(true);
    case ItemId::AlleyPatchUp: return treat(false);
    default: break;
    }
    // Food, drink, and the rest of the services.
    m_core[size_t(Core::Health)] += info.healthCore;
    m_core[size_t(Core::Stamina)] += info.staminaCore;
    m_core[size_t(Core::Focus)] += info.focusCore;
    m_weight += info.kcal / kKcalPerKg;
    m_stress += info.stress;
    if (info.substance != Substance::Count && info.dose > 0.0f) {
        SubstanceState& s = m_sub[size_t(int(info.substance))];
        s.level += info.dose * (info.substance == Substance::Alcohol ? resilience.intoxication : 1.0f);
        s.peak = std::max(s.peak, s.level);
        s.dependence += kParams[size_t(int(info.substance))].addictive * info.dose * (1.0f + s.dependence);
        s.clean = 0.0f;
        if (info.substance == Substance::Alcohol) {
            if (s.level >= 11.0f) {
                m_collapse = "Alcohol poisoning";
                s.level = 6.0f;
            } else if (s.level >= 8.5f && m_passedOut <= 0.0f) {
                m_passedOut = 9.0f;
                extra += " The room tilts. You pass out.";
            }
        }
    }
    if (info.poisonChance > 0.0f && random() < info.poisonChance) {
        float& food = m_sick[size_t(SicknessKind::FoodPoisoning)];
        food = std::max(food, 0.6f + 0.4f * random());
        m_nextRetch = 0.4f + 0.5f * random();
        extra += " ...Your stomach makes a noise you've never heard before.";
    }
    clampAll();
    return std::string(info.line) + extra;
}

std::string Body::usePocket(ItemId id)
{
    int& count = m_pocket[size_t(int(id))];
    if (count <= 0)
        return std::string("You don't have any ") + itemInfo(id).name + ".";
    const ItemInfo& info = itemInfo(id);
    std::string extra;
    switch (id) {
    case ItemId::NicotinePatch:
        if (m_patch > 0.0f)
            return "You've already got a patch on.";
        m_patch = 24.0f;
        break;
    case ItemId::Bandage: {
        Injury* worst = nullptr;
        for (Injury& i : m_injuries)
            if (i.kind == InjuryKind::Bleeding && !i.treated && (!worst || i.severity > worst->severity))
                worst = &i;
        if (!worst)
            return "Nothing's bleeding. Save the bandages.";
        worst->treated = true;
        worst->severity *= 0.6f;
        break;
    }
    case ItemId::ColdMedicine:
        if (sickness(SicknessKind::Cold) <= 0.05f && sickness(SicknessKind::Hangover) <= 0.05f)
            return "You're not sick.";
        m_coldMeds = 8.0f;
        m_sick[size_t(SicknessKind::Hangover)] *= 0.5f;
        break;
    case ItemId::Vial9:
        --count;
        return vial();
    case ItemId::Rush:
        if (level(Substance::Rush) + 1.0f >= 3.0f) {
            --count;
            m_sub[size_t(int(Substance::Rush))].level += 1.0f;
            m_collapse = "Your heart gives out (Rush overdose)";
            m_sub[size_t(int(Substance::Rush))].level = 0.5f;
            return "Your heart hammers, stutters... and stops.";
        }
        break;
    default: break;
    }
    --count;
    m_core[size_t(Core::Health)] += info.healthCore;
    m_core[size_t(Core::Stamina)] += info.staminaCore;
    m_core[size_t(Core::Focus)] += info.focusCore;
    m_stress += info.stress;
    if (info.substance != Substance::Count && info.dose > 0.0f) {
        SubstanceState& s = m_sub[size_t(int(info.substance))];
        s.level += info.dose * (info.substance == Substance::Alcohol ? resilience.intoxication : 1.0f);
        s.peak = std::max(s.peak, s.level);
        float addictive = kParams[size_t(int(info.substance))].addictive;
        if (info.substance == Substance::Painkillers && (has(InjuryKind::BrokenArm) || has(InjuryKind::BrokenLeg) || has(InjuryKind::BrokenRibs)))
            addictive *= 0.6f; // really in pain: less of a high, less of a hook (still a hook)
        s.dependence += addictive * info.dose * (1.0f + s.dependence);
        s.clean = 0.0f;
        if (info.substance == Substance::Painkillers && level(Substance::Painkillers) + 0.35f * level(Substance::Alcohol) >= 5.5f) {
            m_collapse = "You stop breathing (painkillers and booze)";
            s.level = 1.0f;
        }
    }
    clampAll();
    std::string line = info.line;
    if (count > 0)
        line += " (" + std::to_string(count) + " left)";
    return line + extra;
}

std::string Body::sleep(float hours)
{
    if (level(Substance::Rush) > 0.8f)
        return "You lie there with your eyes wide open. Too wired to sleep.";
    if (injuryAmount(InjuryKind::Bleeding) > 0.3f)
        for (const Injury& i : m_injuries)
            if (i.kind == InjuryKind::Bleeding && !i.treated)
                return "You're bleeding. Patch yourself up before you sleep.";
    const bool rough = withdrawal(Substance::Alcohol) + withdrawal(Substance::Rush) + withdrawal(Substance::Painkillers) > 0.5f;
    passTime(hours, true);
    m_awake = 0.0f;
    m_stamina = effects().staminaMax;
    m_focus = 100.0f;
    m_stress -= rough ? 5.0f : 20.0f;
    if (rough)
        m_core[size_t(Core::Focus)] -= 30.0f; // sweats and nightmares
    clampAll();
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s %s.", rough ? "You toss and turn, sweating through the sheets." : "You sleep like a log.",
                  clockText().c_str());
    return buf;
}

void Body::addInjury(InjuryKind k, float severity, bool left)
{
    severity = clamp01(severity * resilience.injurySeverity);
    for (Injury& i : m_injuries)
        if (i.kind == k && (k != InjuryKind::BrokenArm && k != InjuryKind::BrokenLeg ? true : i.left == left)) {
            // Hurt again where it already hurts: worse, and back to square one.
            i.severity = clamp01(std::max(i.severity, severity) + 0.15f);
            i.healed *= 0.5f;
            if (k == InjuryKind::Bleeding)
                i.treated = false;
            return;
        }
    Injury i;
    i.kind = k;
    i.severity = severity;
    i.left = left;
    m_injuries.push_back(i);
    switch (k) {
    case InjuryKind::BrokenArm: say(std::string("Something snaps in your ") + (left ? "left" : "right") + " arm."); break;
    case InjuryKind::BrokenLeg: say(std::string("Your ") + (left ? "left" : "right") + " leg buckles. It's broken."); break;
    case InjuryKind::BrokenRibs: say("Every breath stabs. Cracked ribs."); break;
    case InjuryKind::Concussion: say("Your ears ring. Concussion."); break;
    case InjuryKind::LegWound: say(std::string("A round tears through your ") + (left ? "left" : "right") + " leg. You can still walk on it, just."); break;
    case InjuryKind::Bleeding:
        if (severity > 0.5f)
            say("You're bleeding badly. Bandage it (U) or get to a doctor.");
        break;
    default: break;
    }
}

void Body::addScar(BodySpot spot, ScarKind kind)
{
    for (const Scar& s : m_groom.scars)
        if (s.spot == spot && s.kind == kind)
            return; // one per spot and kind is enough to show
    m_groom.scars.push_back({spot, kind, day()});
}

void Body::applyCheats()
{
    if (cheats.infiniteStamina) {
        m_stamina = effects().staminaMax;
        m_focus = 100.0f;
        m_winded = false;
    }
    if (cheats.noInjuries) {
        m_injuries.clear();
        if (m_healthChange < 0.0f)
            m_healthChange = 0.0f;
    }
    if (cheats.noSubstances) {
        for (SubstanceState& s : m_sub)
            s = SubstanceState{};
        m_sick.fill(0.0f);
        m_collapse.clear();
    }
    if (cheats.maxCores)
        m_core.fill(100.0f);
}

float Resilience::hitDamage(HitZone zone, float raw) const
{
    const int z = std::clamp(int(zone), 0, int(HitZone::Count) - 1);
    return std::min(raw * zoneDamage[z], maxSingleHit);
}

bool Body::removeTattoo(BodySpot spot)
{
    auto& t = m_groom.tattoos;
    const auto it = std::find_if(t.begin(), t.end(), [spot](const Tattoo& x) { return x.spot == spot; });
    if (it == t.end())
        return false;
    t.erase(it);
    return true;
}

void Body::hurt(Cause cause, float amount, HitZone zone)
{
    if (amount <= 0.0f || cheats.noInjuries)
        return;
    const bool left = random() < 0.5f;
    // Breaks and concussions: rarer for Teo than for anyone else.
    auto odds = [this](float p) { return random() < p * resilience.injuryChance; };
    switch (cause) {
    case Cause::Gunshot: {
        addInjury(InjuryKind::Bleeding, 0.3f + amount / 60.0f, left);
        BodySpot spot = BodySpot::Chest;
        switch (zone) {
        case HitZone::Head:
            // A graze along the skull: it rings his bell, it doesn't kill him.
            addInjury(InjuryKind::Concussion, 0.5f + amount / 80.0f, false);
            say("A round clips your head. Your ears ring.");
            spot = random() < 0.5f ? BodySpot::Face : BodySpot::Neck;
            break;
        case HitZone::Arm:
            if (amount > 12.0f && odds(0.4f))
                addInjury(InjuryKind::BrokenArm, 0.7f, left);
            spot = left ? BodySpot::LeftArm : BodySpot::RightArm;
            break;
        case HitZone::Leg:
            if (amount > 12.0f && odds(0.4f))
                addInjury(InjuryKind::BrokenLeg, 0.7f, left);
            else
                addInjury(InjuryKind::LegWound, std::clamp(0.45f + amount / 50.0f, 0.45f, 0.9f), left); // he limps on it for days
            spot = left ? BodySpot::LeftLeg : BodySpot::RightLeg;
            break;
        default:
            if (amount > 15.0f && odds(0.25f))
                addInjury(InjuryKind::BrokenRibs, 0.6f, false);
            spot = random() < 0.6f ? BodySpot::Chest : BodySpot::Back;
            break;
        }
        addScar(spot, ScarKind::Bullet);
        m_stress += zone == HitZone::Head ? 12.0f : 6.0f;
        break;
    }
    case Cause::Fall: // amount: landing speed, m/s
        addInjury(InjuryKind::Bruising, clamp01((amount - 6.0f) / 8.0f), left);
        if (amount > 9.0f && odds((amount - 9.0f) / 6.0f))
            addInjury(InjuryKind::BrokenLeg, clamp01(0.5f + (amount - 9.0f) / 10.0f), left);
        if (amount > 14.0f && odds(0.5f))
            addInjury(InjuryKind::Concussion, 0.6f, false);
        m_stress += 3.0f;
        break;
    case Cause::Crash: // amount: speed lost, m/s
        addInjury(InjuryKind::Bruising, clamp01(amount / 25.0f), left);
        if (amount > 15.0f && odds(0.4f))
            addInjury(InjuryKind::BrokenRibs, 0.6f, false);
        if (amount > 14.0f && odds(0.4f))
            addInjury(InjuryKind::Concussion, clamp01(amount / 30.0f), false);
        if (amount > 16.0f && random() < 0.5f) {
            addInjury(InjuryKind::Bleeding, 0.35f, left);
            addScar(random() < 0.5f ? BodySpot::Face : (left ? BodySpot::LeftArm : BodySpot::RightArm), ScarKind::Cut);
        }
        if (amount > 18.0f)
            addScar(left ? BodySpot::LeftLeg : BodySpot::RightLeg, ScarKind::RoadRash);
        // The footwell pushed in around the legs (CarCrash::cabinIntrusion).
        if (zone == HitZone::Leg && amount > 10.0f && odds((amount - 10.0f) / 10.0f))
            addInjury(InjuryKind::BrokenLeg, clamp01(0.4f + (amount - 10.0f) / 15.0f), left);
        m_stress += 8.0f;
        break;
    case Cause::Melee:
        addInjury(InjuryKind::Bruising, clamp01(amount / 40.0f), left);
        if ((amount > 30.0f || zone == HitZone::Head) && odds(0.2f))
            addInjury(InjuryKind::Concussion, 0.4f, false);
        m_stress += 3.0f;
        break;
    case Cause::Animal:
        addInjury(InjuryKind::Bleeding, 0.25f + amount / 80.0f, left);
        addScar(left ? BodySpot::LeftArm : BodySpot::RightArm, ScarKind::Claws);
        m_stress += 10.0f;
        break;
    }
    clampAll();
}

int Body::treatmentCost(bool hospital) const
{
    int cost = hospital ? 250 : 200;
    for (const Injury& i : m_injuries) {
        switch (i.kind) {
        case InjuryKind::BrokenArm:
        case InjuryKind::BrokenLeg:
        case InjuryKind::BrokenRibs: cost += hospital ? 600 : 150; break;
        case InjuryKind::Bleeding: cost += hospital ? 200 : 80; break;
        case InjuryKind::Concussion: cost += hospital ? 300 : 0; break;
        case InjuryKind::LegWound: cost += hospital ? 250 : 90; break;
        default: break;
        }
    }
    if (hospital)
        for (float s : m_sick)
            if (s > 0.05f)
                cost += 120;
    return cost;
}

std::string Body::treat(bool hospital)
{
    if (hospital) {
        passTime(3.0f, false);
        for (Injury& i : m_injuries) {
            i.treated = true;
            if (i.kind == InjuryKind::BrokenArm || i.kind == InjuryKind::BrokenLeg || i.kind == InjuryKind::BrokenRibs) {
                i.healed = std::max(i.healed, 0.6f); // set, in a cast
                addScar(i.kind == InjuryKind::BrokenRibs ? BodySpot::Chest
                        : i.kind == InjuryKind::BrokenArm ? (i.left ? BodySpot::LeftArm : BodySpot::RightArm)
                                                           : (i.left ? BodySpot::LeftLeg : BodySpot::RightLeg),
                        ScarKind::Surgery);
            }
            if (i.kind == InjuryKind::LegWound)
                i.healed = std::max(i.healed, 0.4f); // cleaned and stitched: still sore to walk on
        }
        m_injuries.erase(std::remove_if(m_injuries.begin(), m_injuries.end(),
                                        [](const Injury& i) {
                                            return i.kind == InjuryKind::Bleeding || i.kind == InjuryKind::Bruising ||
                                                   i.kind == InjuryKind::Concussion;
                                        }),
                         m_injuries.end());
        for (float& s : m_sick)
            s *= 0.2f;
        m_sick[size_t(SicknessKind::Infection)] = 0.0f;
        m_core[size_t(Core::Health)] += 40.0f;
        m_healthChange += 100.0f;
        clampAll();
        return "Stitched, set, scanned and billed. Bones in casts, wounds closed.";
    }
    passTime(1.0f, false);
    for (Injury& i : m_injuries) {
        i.treated = true;
        i.healed = std::max(i.healed, 0.7f * (1.0f - i.healed) + i.healed);
    }
    m_injuries.erase(std::remove_if(m_injuries.begin(), m_injuries.end(),
                                    [](const Injury& i) { return i.kind == InjuryKind::Bleeding; }),
                     m_injuries.end());
    m_core[size_t(Core::Health)] += 25.0f;
    m_healthChange += 60.0f;
    std::string line = "A kitchen table, a bottle of vodka, steady hands. Mostly steady.";
    if (random() < 0.12f) {
        m_sick[size_t(SicknessKind::Infection)] = 0.8f;
        line += " ...The wound feels hot by morning. It's infected.";
    }
    clampAll();
    return line;
}

std::string Body::vial(int outcome)
{
    if (outcome < 0)
        outcome = std::min(2, int(random() * 3.0f));
    m_hueTime = 6.0f;
    switch (outcome) {
    case 0: // instant full heal
        m_injuries.clear();
        m_sick.fill(0.0f);
        m_core = {100.0f, 100.0f, 100.0f};
        m_stamina = effects().staminaMax;
        m_focus = 100.0f;
        m_stress = 10.0f;
        for (SubstanceState& s : m_sub)
            s.clean = 0.0f, s.level = std::min(s.level, 0.1f);
        m_healthChange += 100.0f;
        say("Heat floods through you. Every ache, every break, gone. You feel brand new.");
        return "Vial No. 9: you're healed. Completely.";
    case 1: // fully boosted
        m_boosted = 24.0f;
        m_core = {100.0f, 100.0f, 100.0f};
        m_stamina = 160.0f;
        m_focus = 100.0f;
        m_healthChange += 100.0f;
        say("Your veins light up gold. You could outrun a car.");
        return "Vial No. 9: fortified for a day. Everything maxed.";
    default: { // worse
        m_hueTime = 90.0f;
        m_core = {std::min(core(Core::Health), 15.0f), std::min(core(Core::Stamina), 15.0f), std::min(core(Core::Focus), 15.0f)};
        m_stress += 40.0f;
        m_sick[size_t(SicknessKind::Infection)] = 1.0f;
        if (random() < 0.5f)
            addInjury(InjuryKind::Bleeding, 0.5f, false);
        else
            addInjury(InjuryKind::Concussion, 0.8f, false);
        m_healthChange -= 25.0f;
        clampAll();
        say("The colours bend. Your gums bleed. That was not the good batch.");
        return "Vial No. 9: bad batch. You feel terrible.";
    }
    }
}

// ---------------------------------------------------------------------------
// Saving: "body <what> ..." lines in the game's save file.

void Body::save(std::ostream& f) const
{
    f << "body clock " << m_clock << " " << m_awake << "\n";
    f << "body cores " << m_core[0] << " " << m_core[1] << " " << m_core[2] << " " << m_stamina << " " << m_focus << " "
      << m_stress << "\n";
    f << "body build " << m_weight << " " << m_fitness << " " << m_exercisedToday << "\n";
    for (int i = 0; i < kSubstanceCount; ++i) {
        const SubstanceState& s = m_sub[size_t(i)];
        f << "body sub " << i << " " << s.level << " " << s.dependence << " " << s.clean << " " << s.peak << "\n";
    }
    f << "body sick";
    for (float s : m_sick)
        f << " " << s;
    f << "\n";
    f << "body timers " << m_coldMeds << " " << m_patch << " " << m_support << " " << m_music << " " << m_boosted << "\n";
    for (int i = 0; i < kItemCount; ++i)
        if (m_pocket[size_t(i)] > 0)
            f << "body pocket " << i << " " << m_pocket[size_t(i)] << "\n";
    for (const Injury& i : m_injuries)
        f << "body injury " << int(i.kind) << " " << i.severity << " " << i.healed << " " << int(i.treated) << " "
          << int(i.left) << "\n";
    f << "body groom " << m_groom.hairCm << " " << m_groom.beardMm << " " << m_groom.hairStyle << " " << m_groom.beardStyle
      << "\n";
    for (const Tattoo& t : m_groom.tattoos)
        f << "body tattoo " << int(t.spot) << " " << t.design << "\n";
    for (const Scar& s : m_groom.scars)
        f << "body scar " << int(s.spot) << " " << int(s.kind) << " " << s.day << "\n";
    f << "body profile " << profile.age << "\n";
}

bool Body::loadLine(const std::string& line)
{
    std::istringstream s(line);
    std::string tag, what;
    if (!(s >> tag) || tag != "body" || !(s >> what))
        return false;
    if (what == "clock") {
        s >> m_clock >> m_awake;
    } else if (what == "cores") {
        s >> m_core[0] >> m_core[1] >> m_core[2] >> m_stamina >> m_focus >> m_stress;
    } else if (what == "build") {
        s >> m_weight >> m_fitness >> m_exercisedToday;
    } else if (what == "sub") {
        int i = -1;
        SubstanceState st;
        if (s >> i >> st.level >> st.dependence >> st.clean >> st.peak && i >= 0 && i < kSubstanceCount)
            m_sub[size_t(i)] = st;
    } else if (what == "sick") {
        for (float& v : m_sick)
            s >> v;
    } else if (what == "timers") {
        s >> m_coldMeds >> m_patch >> m_support >> m_music >> m_boosted;
    } else if (what == "pocket") {
        int i = -1, n = 0;
        if (s >> i >> n && i >= 0 && i < kItemCount)
            m_pocket[size_t(i)] = std::max(n, 0);
    } else if (what == "injury") {
        int k = 0, treated = 0, left = 0;
        Injury inj;
        if (s >> k >> inj.severity >> inj.healed >> treated >> left && k >= 0 && k < int(InjuryKind::Count)) {
            inj.kind = InjuryKind(k);
            inj.treated = treated != 0;
            inj.left = left != 0;
            m_injuries.push_back(inj);
        }
    } else if (what == "groom") {
        s >> m_groom.hairCm >> m_groom.beardMm >> m_groom.hairStyle >> m_groom.beardStyle;
    } else if (what == "tattoo") {
        int spot = 0, design = 0;
        if (s >> spot >> design && spot >= 0 && spot < int(BodySpot::Count))
            m_groom.tattoos.push_back({BodySpot(spot), design});
    } else if (what == "scar") {
        int spot = 0, kind = 0, d = 0;
        if (s >> spot >> kind >> d && spot >= 0 && spot < int(BodySpot::Count))
            m_groom.scars.push_back({BodySpot(spot), ScarKind(kind), d});
    } else if (what == "profile") {
        s >> profile.age;
        profile.age = std::clamp(profile.age, 18.0f, 80.0f);
    } else {
        return true; // ours, from a newer version: skip it
    }
    clampAll();
    return true;
}

// ---------------------------------------------------------------------------
// Dev menu / test hooks

const std::vector<const char*>& Body::devCommandList()
{
    static const std::vector<const char*> v{
        "heal",          "reset",           "cores 100 100 100", "cores 5 5 5",        "drunk 6",
        "high rush",     "high haze",       "pills 2",           "hooked nicotine",    "hooked alcohol",
        "withdrawal nicotine", "withdrawal alcohol", "withdrawal rush", "break leg", "break arm",
        "break ribs",    "bleed",           "concussion",        "sick cold",          "sick food",
        "sick hangover", "sick infection",  "stress 90",         "stress 10",          "weight 120",
        "weight 65",     "fitness 0.9",     "beard 30",          "hair 20",            "tattoo",
        "vial heal",     "vial boost",      "vial worse",        "time 12",            "pocket"};
    return v;
}

bool Body::devCommand(const std::string& command)
{
    std::istringstream s(command);
    std::string what, arg;
    s >> what;
    s >> arg;
    auto num = [&](float fallback) {
        try {
            return arg.empty() ? fallback : std::stof(arg);
        } catch (...) {
            return fallback;
        }
    };
    auto substance = [&](const std::string& n) {
        if (n == "nicotine" || n == "smokes") return Substance::Nicotine;
        if (n == "alcohol" || n == "booze") return Substance::Alcohol;
        if (n == "rush") return Substance::Rush;
        if (n == "haze") return Substance::Haze;
        if (n == "pills" || n == "painkillers") return Substance::Painkillers;
        return Substance::Count;
    };
    if (what == "heal") {
        m_injuries.clear();
        m_sick.fill(0.0f);
        m_core = {100.0f, 100.0f, 100.0f};
        m_stamina = 160.0f;
        m_focus = 100.0f;
        m_healthChange += 100.0f;
        for (SubstanceState& st : m_sub)
            st = {};
        m_stress = 10.0f;
        m_patch = m_support = m_boosted = 0.0f;
        m_hueTime = m_retch = m_passedOut = 0.0f;
    } else if (what == "reset") {
        const uint64_t rng = m_rng;
        *this = Body(rng);
    } else if (what == "cores") {
        float h = num(100.0f), st = h, f = h;
        s >> st >> f;
        m_core = {h, st, f};
    } else if (what == "drunk") {
        m_sub[size_t(Substance::Alcohol)].level = num(6.0f);
        m_sub[size_t(Substance::Alcohol)].peak = num(6.0f);
    } else if (what == "high") {
        const Substance sub = arg == "haze" ? Substance::Haze : Substance::Rush;
        m_sub[size_t(int(sub))].level = 1.2f;
        m_sub[size_t(int(sub))].peak = 1.2f;
    } else if (what == "pills") {
        m_sub[size_t(Substance::Painkillers)].level = num(2.0f);
    } else if (what == "hooked" || what == "withdrawal") {
        const Substance sub = substance(arg);
        if (sub == Substance::Count)
            return false;
        SubstanceState& st = m_sub[size_t(int(sub))];
        st.dependence = 0.8f;
        if (what == "withdrawal") {
            st.level = 0.0f;
            const SubstanceParams& p = kParams[size_t(int(sub))];
            st.clean = p.onset + p.ramp;
        }
    } else if (what == "break") {
        const InjuryKind k = arg == "arm" ? InjuryKind::BrokenArm : arg == "ribs" ? InjuryKind::BrokenRibs : InjuryKind::BrokenLeg;
        addInjury(k, 0.9f, false);
    } else if (what == "bleed") {
        addInjury(InjuryKind::Bleeding, num(0.8f), false);
    } else if (what == "concussion") {
        addInjury(InjuryKind::Concussion, 0.8f, false);
    } else if (what == "sick") {
        const SicknessKind k = arg == "food"        ? SicknessKind::FoodPoisoning
                               : arg == "hangover"  ? SicknessKind::Hangover
                               : arg == "infection" ? SicknessKind::Infection
                                                    : SicknessKind::Cold;
        m_sick[size_t(int(k))] = 0.9f;
        if (k == SicknessKind::FoodPoisoning)
            m_nextRetch = 0.05f;
    } else if (what == "stress") {
        m_stress = num(90.0f);
    } else if (what == "weight") {
        m_weight = num(120.0f);
    } else if (what == "fitness") {
        m_fitness = num(0.9f);
    } else if (what == "beard") {
        m_groom.beardMm = num(30.0f);
    } else if (what == "hair") {
        m_groom.hairCm = num(20.0f);
    } else if (what == "tattoo") {
        use(ItemId::Tattoo, int(random() * float(tattooDesigns().size())));
    } else if (what == "vial") {
        vial(arg == "heal" ? 0 : arg == "boost" ? 1 : arg == "worse" ? 2 : -1);
    } else if (what == "time") {
        passTime(num(12.0f), false);
    } else if (what == "pocket") {
        for (ItemId id : {ItemId::Cigarettes, ItemId::NicotinePatch, ItemId::ColdMedicine, ItemId::Painkillers,
                          ItemId::Bandage, ItemId::Rush, ItemId::Haze, ItemId::Vial9})
            stock(id, itemInfo(id).pocketCount);
    } else {
        return false;
    }
    clampAll();
    return true;
}

} // namespace sandbox::body
