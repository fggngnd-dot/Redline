#include "Fish.h"

#include "Island.h"
#include "World.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::wildlife {

namespace {

constexpr uint8_t L(int lure) { return uint8_t(1u << lure); }
constexpr uint8_t kAllLures = 0x3f;

// Length-weight curves (W = a L^b, grams and centimetres total length) are the
// standard-weight / FishBase figures for each species; lengths and the preferred
// temperatures and depths from state DNR fish guides.
const FishInfo kFish[kFishKindCount] = {
    // name               waters                                min  max   rec    a        b     depth girth back                     side                      belly                     mark                      pattern               tail  snout  whisk  cold  warm  depth dawn  day   night lures                                                        power jump   school  $/kg  keep
    {"Bluegill",          WaterLake | WaterRiver | WaterTarn,   12,  23,   38,    0.0204f, 3.07f, 0.48f, 0.38f, {0.10f, 0.14f, 0.10f}, {0.22f, 0.28f, 0.20f}, {0.62f, 0.36f, 0.10f}, {0.06f, 0.09f, 0.08f}, FishPattern::Bars,     0.35f, false, false, 20.0f, 28.0f, 1.5f, 1.0f, 0.8f, 0.2f, L(LureWorm) | L(LureJig) | L(LureSpinner),             0.7f, false, true,  9.0f, 0.0f},
    {"Yellow perch",      WaterLake | WaterRiver | WaterTarn,   15,  30,   45,    0.0087f, 3.15f, 0.27f, 0.45f, {0.16f, 0.20f, 0.06f}, {0.55f, 0.48f, 0.12f}, {0.75f, 0.72f, 0.60f}, {0.08f, 0.10f, 0.04f}, FishPattern::Bars,     0.45f, false, false, 17.0f, 24.0f, 4.0f, 1.0f, 0.9f, 0.1f, L(LureWorm) | L(LureJig) | L(LureSpinner),             0.7f, false, true, 14.0f, 0.0f},
    {"Black crappie",     WaterLake | WaterRiver,               18,  33,   48,    0.0110f, 3.13f, 0.42f, 0.32f, {0.12f, 0.16f, 0.13f}, {0.48f, 0.50f, 0.44f}, {0.78f, 0.78f, 0.72f}, {0.05f, 0.06f, 0.05f}, FishPattern::Spots,    0.40f, false, false, 18.0f, 25.0f, 3.0f, 1.0f, 0.5f, 0.7f, L(LureWorm) | L(LureJig),                                0.6f, false, true, 12.0f, 20.0f},
    {"Largemouth bass",   WaterLake | WaterRiver | WaterMarsh,  28,  50,   75,    0.0117f, 3.08f, 0.28f, 0.48f, {0.08f, 0.14f, 0.05f}, {0.28f, 0.36f, 0.14f}, {0.78f, 0.78f, 0.66f}, {0.05f, 0.08f, 0.03f}, FishPattern::Stripe,   0.35f, false, false, 21.0f, 29.0f, 2.0f, 1.0f, 0.6f, 0.5f, L(LureWorm) | L(LureSpinner) | L(LureCrankbait) | L(LureJig), 1.2f, true,  false, 8.0f, 30.0f},
    {"Smallmouth bass",   WaterLake | WaterRiver | WaterStream, 25,  45,   63,    0.0105f, 3.12f, 0.27f, 0.46f, {0.16f, 0.13f, 0.06f}, {0.38f, 0.30f, 0.14f}, {0.76f, 0.72f, 0.58f}, {0.12f, 0.09f, 0.04f}, FishPattern::Bars,     0.35f, false, false, 18.0f, 26.0f, 3.0f, 1.0f, 0.7f, 0.3f, L(LureWorm) | L(LureSpinner) | L(LureCrankbait) | L(LureJig), 1.45f, true, false, 8.0f, 30.0f},
    {"Walleye",           WaterLake | WaterRiver,               35,  60,   90,    0.0066f, 3.13f, 0.20f, 0.70f, {0.20f, 0.18f, 0.06f}, {0.52f, 0.44f, 0.18f}, {0.80f, 0.80f, 0.74f}, {0.10f, 0.09f, 0.04f}, FishPattern::Bars,     0.45f, false, false, 16.0f, 23.0f, 6.0f, 1.0f, 0.15f, 0.9f, L(LureWorm) | L(LureCrankbait) | L(LureJig),          0.9f, false, true, 18.0f, 38.0f},
    {"Northern pike",     WaterLake | WaterRiver | WaterTarn,   55,  95,   130,   0.0040f, 3.09f, 0.16f, 0.75f, {0.06f, 0.11f, 0.04f}, {0.22f, 0.30f, 0.10f}, {0.82f, 0.82f, 0.70f}, {0.70f, 0.70f, 0.40f}, FishPattern::PaleSpots, 0.55f, true,  false, 15.0f, 22.0f, 2.5f, 1.0f, 0.8f, 0.1f, L(LureSpinner) | L(LureCrankbait) | L(LureSpoon),     1.1f, false, false, 5.0f, 60.0f},
    {"Muskellunge",       WaterLake | WaterRiver,               80,  120,  150,   0.0029f, 3.18f, 0.16f, 0.75f, {0.18f, 0.20f, 0.10f}, {0.46f, 0.46f, 0.28f}, {0.82f, 0.80f, 0.70f}, {0.10f, 0.12f, 0.06f}, FishPattern::Tiger,    0.55f, true,  false, 18.0f, 25.0f, 3.0f, 1.0f, 0.7f, 0.2f, L(LureCrankbait) | L(LureSpoon) | L(LureSpinner),     1.2f, true,  false, 0.0f, 0.0f},
    {"Channel catfish",   WaterRiver | WaterLake,               35,  70,   110,   0.0057f, 3.17f, 0.17f, 0.95f, {0.16f, 0.18f, 0.20f}, {0.40f, 0.42f, 0.44f}, {0.82f, 0.82f, 0.80f}, {0.06f, 0.06f, 0.07f}, FishPattern::Spots,    0.80f, false, true,  24.0f, 30.0f, 3.0f, 0.8f, 0.2f, 1.0f, L(LureWorm) | L(LureCutbait),                            1.0f, false, false, 7.0f, 0.0f},
    {"Common carp",       WaterRiver | WaterLake,               45,  75,   110,   0.0139f, 3.03f, 0.30f, 0.60f, {0.24f, 0.20f, 0.08f}, {0.55f, 0.42f, 0.14f}, {0.78f, 0.66f, 0.40f}, {0.20f, 0.16f, 0.06f}, FishPattern::Plain,    0.45f, false, true,  20.0f, 28.0f, 2.0f, 0.7f, 0.5f, 0.6f, L(LureWorm) | L(LureCutbait),                            1.05f, false, true, 1.5f, 0.0f},
    {"Lake trout",        WaterLake | WaterTarn,                50,  85,   120,   0.0071f, 3.08f, 0.20f, 0.70f, {0.10f, 0.13f, 0.12f}, {0.30f, 0.34f, 0.32f}, {0.86f, 0.86f, 0.84f}, {0.80f, 0.80f, 0.74f}, FishPattern::PaleSpots, 0.75f, false, false, 8.0f,  12.0f, 18.0f, 1.0f, 0.6f, 0.2f, L(LureSpoon) | L(LureJig) | L(LureCrankbait),        1.1f, false, false, 16.0f, 0.0f},
    {"Brook trout",       WaterStream | WaterTarn,              15,  30,   55,    0.0094f, 3.07f, 0.22f, 0.65f, {0.06f, 0.10f, 0.06f}, {0.20f, 0.24f, 0.14f}, {0.80f, 0.36f, 0.12f}, {0.80f, 0.72f, 0.30f}, FishPattern::PaleSpots, 0.25f, false, false, 11.0f, 16.0f, 0.8f, 1.0f, 0.6f, 0.3f, L(LureWorm) | L(LureSpinner),                            1.1f, true,  false, 20.0f, 18.0f},
    {"Rainbow trout",     WaterStream | WaterTarn | WaterLake,  25,  55,   90,    0.0107f, 3.03f, 0.23f, 0.60f, {0.14f, 0.20f, 0.16f}, {0.62f, 0.62f, 0.56f}, {0.86f, 0.86f, 0.84f}, {0.70f, 0.24f, 0.26f}, FishPattern::Spots,    0.40f, false, false, 12.0f, 18.0f, 1.2f, 1.0f, 0.6f, 0.2f, L(LureWorm) | L(LureSpinner) | L(LureSpoon),          1.3f, true,  false, 15.0f, 25.0f},
    {"Lake sturgeon",     WaterLake | WaterRiver,               100, 160,  220,   0.0023f, 3.19f, 0.13f, 0.95f, {0.20f, 0.20f, 0.18f}, {0.38f, 0.38f, 0.34f}, {0.70f, 0.68f, 0.62f}, {0.16f, 0.15f, 0.13f}, FishPattern::Plain,    0.70f, false, true,  14.0f, 20.0f, 8.0f, 0.5f, 0.3f, 0.6f, L(LureWorm) | L(LureCutbait),                            1.0f, true,  false, 0.0f, 0.0f},
    {"Bowfin",            WaterRiver | WaterMarsh,              40,  65,   90,    0.0075f, 3.10f, 0.20f, 0.70f, {0.12f, 0.14f, 0.08f}, {0.34f, 0.36f, 0.20f}, {0.70f, 0.66f, 0.46f}, {0.03f, 0.03f, 0.02f}, FishPattern::EyeSpot,  0.00f, false, false, 22.0f, 30.0f, 1.5f, 1.0f, 0.5f, 0.6f, L(LureWorm) | L(LureSpinner) | L(LureCutbait),        1.3f, false, false, 1.0f, 0.0f},
    {"Longnose gar",      WaterRiver | WaterMarsh,              60,  110,  150,   0.0008f, 3.25f, 0.10f, 0.95f, {0.16f, 0.18f, 0.10f}, {0.40f, 0.42f, 0.28f}, {0.80f, 0.80f, 0.70f}, {0.06f, 0.06f, 0.04f}, FishPattern::Spots,    0.20f, true,  false, 22.0f, 30.0f, 0.6f, 0.8f, 0.7f, 0.3f, L(LureSpinner) | L(LureCutbait),                         0.9f, true,  false, 0.0f, 0.0f},
    {"Red drum",          WaterSea | WaterMarsh,                45,  85,   120,   0.0089f, 3.06f, 0.26f, 0.60f, {0.36f, 0.22f, 0.12f}, {0.70f, 0.46f, 0.30f}, {0.86f, 0.84f, 0.80f}, {0.02f, 0.02f, 0.02f}, FishPattern::EyeSpot,  0.25f, false, false, 20.0f, 28.0f, 1.5f, 1.0f, 0.6f, 0.6f, L(LureCutbait) | L(LureJig) | L(LureSpoon) | L(LureWorm), 1.3f, false, true, 11.0f, 46.0f},
    {"Snook",             WaterSea | WaterMarsh,                50,  85,   120,   0.0067f, 3.07f, 0.22f, 0.65f, {0.30f, 0.30f, 0.20f}, {0.72f, 0.72f, 0.62f}, {0.88f, 0.88f, 0.86f}, {0.04f, 0.04f, 0.04f}, FishPattern::Stripe,   0.55f, false, false, 23.0f, 30.0f, 1.5f, 1.0f, 0.4f, 0.8f, L(LureJig) | L(LureCrankbait) | L(LureCutbait),        1.35f, true, false, 0.0f, 0.0f},
    {"Tarpon",            WaterSea | WaterMarsh,                110, 170,  240,   0.0098f, 3.00f, 0.25f, 0.45f, {0.22f, 0.28f, 0.30f}, {0.86f, 0.88f, 0.90f}, {0.92f, 0.92f, 0.92f}, {0.30f, 0.34f, 0.36f}, FishPattern::Plain,    0.95f, false, false, 24.0f, 30.0f, 2.0f, 1.0f, 0.4f, 0.6f, L(LureJig) | L(LureCutbait) | L(LureSpoon),           1.5f, true,  true, 0.0f, 0.0f},
    {"Striped bass",      WaterSea | WaterMarsh | WaterRiver,   50,  90,   130,   0.0089f, 3.08f, 0.24f, 0.60f, {0.14f, 0.18f, 0.22f}, {0.72f, 0.74f, 0.74f}, {0.88f, 0.88f, 0.88f}, {0.10f, 0.10f, 0.12f}, FishPattern::Lines,    0.60f, false, false, 15.0f, 22.0f, 3.0f, 1.0f, 0.5f, 0.7f, L(LureCutbait) | L(LureSpoon) | L(LureCrankbait) | L(LureJig), 1.3f, false, true, 12.0f, 71.0f},
};

// How common each kind is where it lives (panfish everywhere, a muskie a rare thing).
const float kAbundance[kFishKindCount] = {
    1.0f, 0.9f, 0.5f, 0.6f, 0.5f, 0.35f, 0.3f, 0.06f, 0.4f, 0.35f, 0.25f, 0.8f, 0.5f, 0.04f, 0.2f, 0.15f, 0.5f, 0.3f, 0.1f, 0.35f,
};

const HerpInfo kHerps[kHerpKindCount] = {
    // name              turtle  length back                     belly                    mark                    spook  minC
    {"American bullfrog", false, 0.15f, {0.25f, 0.31f, 0.12f}, {0.86f, 0.84f, 0.66f}, {0.12f, 0.14f, 0.07f}, 4.5f, 14.0f},
    {"Green frog",        false, 0.08f, {0.30f, 0.38f, 0.15f}, {0.88f, 0.86f, 0.72f}, {0.14f, 0.16f, 0.08f}, 3.5f, 11.0f},
    {"Leopard frog",      false, 0.08f, {0.36f, 0.48f, 0.24f}, {0.90f, 0.88f, 0.80f}, {0.08f, 0.12f, 0.06f}, 4.0f, 9.0f},
    {"Painted turtle",    true,  0.15f, {0.11f, 0.12f, 0.09f}, {0.86f, 0.62f, 0.18f}, {0.78f, 0.22f, 0.10f}, 18.0f, 12.0f},
    {"Red-eared slider",  true,  0.22f, {0.20f, 0.22f, 0.12f}, {0.82f, 0.76f, 0.40f}, {0.78f, 0.16f, 0.08f}, 20.0f, 14.0f},
};

const char* const kLureNames[LureCount] = {"Nightcrawler and bobber", "Inline spinner", "Crankbait", "Jig", "Spoon", "Cut bait"};

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

const FishInfo& fishInfo(FishKind kind) { return kFish[std::min(int(kind), kFishKindCount - 1)]; }

float fishWeightKg(FishKind kind, float cm)
{
    const FishInfo& f = fishInfo(kind);
    return f.lwA * std::pow(std::max(cm, 1.0f), f.lwB) / 1000.0f;
}

const char* lureName(int lure) { return kLureNames[std::clamp(lure, 0, LureCount - 1)]; }

const HerpInfo& herpInfo(HerpKind kind) { return kHerps[std::min(int(kind), kHerpKindCount - 1)]; }

uint8_t watersAt(const World& world, glm::vec2 p, float* surface)
{
    const Island& is = world.island();
    float level = kWaterLevel;
    if (is.inlandWater(p, &level)) {
        if (surface)
            *surface = level;
        for (const Island::Tarn& t : is.tarns())
            if (glm::distance(p, t.centre) < t.radius)
                return WaterTarn;
        return WaterStream;
    }
    if (surface)
        *surface = kWaterLevel;
    if (is.heightAt(p) > kWaterLevel - 0.05f)
        return WaterNone;
    if (is.inLake(p))
        return WaterLake;
    const RiverInfo r = is.river(p);
    if (r.distance < r.halfWidth + 2.0f)
        return WaterRiver;
    if (is.saltMarsh(p) > 0.25f)
        return uint8_t(WaterMarsh | WaterSea);
    return WaterSea;
}

float waterDepth(const World& world, glm::vec2 p)
{
    float surface = kWaterLevel;
    if (watersAt(world, p, &surface) == WaterNone)
        return 0.0f;
    return std::max(0.0f, surface - world.island().heightAt(p));
}

float waterTempC(uint8_t waters, float dayOfYear)
{
    if (dayOfYear < 0.0f)
        return 17.0f;
    // Surface water peaks about a month after the air (Lake Michigan: ~21 C in mid
    // August, ~3 C in February); streams stay cold, shallow rivers and marsh warm.
    float mean = 11.0f, amp = 10.0f;
    if (waters & WaterStream) {
        mean = 9.0f;
        amp = 6.0f;
    } else if (waters & WaterTarn) {
        mean = 8.5f;
        amp = 8.5f;
    } else if (waters & WaterMarsh) {
        mean = 17.0f;
        amp = 10.0f;
    } else if (waters & WaterSea) {
        mean = 18.0f;
        amp = 7.0f;
    } else if (waters & WaterRiver) {
        mean = 13.0f;
        amp = 11.0f;
    }
    const float t = mean + amp * std::cos(glm::two_pi<float>() * (dayOfYear - 225.0f) / 365.0f);
    return std::max(t, 1.0f);
}

float feedingChance(FishKind kind, float hour, float waterC, int lure)
{
    const FishInfo& f = fishInfo(kind);
    if (lure >= 0 && !(f.lures & L(lure)))
        return 0.0f;
    float time = f.day;
    if (hour >= 0.0f) {
        // Dawn and dusk round 6:00 and 19:00, night after 21:00.
        const float dawn = std::max(0.0f, 1.0f - std::abs(hour - 6.5f) / 1.8f);
        const float dusk = std::max(0.0f, 1.0f - std::abs(hour - 19.0f) / 1.8f);
        const float night = hour > 21.0f || hour < 4.5f ? 1.0f : 0.0f;
        time = std::max({f.day * (1.0f - night), f.dawnDusk * std::max(dawn, dusk), f.night * night});
    }
    // Off its best temperature it slows down; in near-freezing water hardly anything feeds.
    float temp = 1.0f;
    if (waterC < f.coldC)
        temp = smooth(f.coldC - 12.0f, f.coldC, waterC) * 0.85f + 0.15f;
    else if (waterC > f.warmC)
        temp = 1.0f - smooth(f.warmC, f.warmC + 8.0f, waterC) * 0.7f;
    return std::clamp(time * temp, 0.0f, 1.0f);
}

bool findShore(const World& world, glm::vec2 from, glm::vec2& shore, glm::vec2& out, float maxRadius)
{
    for (int ring = 0; float(ring) * 40.0f < maxRadius; ++ring) {
        const int around = ring == 0 ? 1 : 24;
        for (int k = 0; k < around; ++k) {
            const float a = float(k) / float(around) * glm::two_pi<float>();
            const glm::vec2 p = from + glm::vec2(std::sin(a), std::cos(a)) * (float(ring) * 40.0f);
            if (watersAt(world, p) != WaterNone || world.island().river(p).walled)
                continue;
            for (int j = 0; j < 16; ++j) {
                const float b = float(j) / 16.0f * glm::two_pi<float>();
                const glm::vec2 dir(std::sin(b), std::cos(b));
                bool wet = watersAt(world, p + dir * 1.0f) == WaterNone;
                for (float d = 4.0f; d <= 18.0f && wet; d += 1.5f)
                    wet = waterDepth(world, p + dir * d) > (d < 9.0f ? 0.3f : 1.0f);
                if (wet) {
                    shore = p;
                    out = dir;
                    return true;
                }
            }
        }
    }
    return false;
}

FishSystem::FishSystem() = default;

void FishSystem::clear()
{
    m_fish.clear();
    m_herps.clear();
    m_plops.clear();
    m_strike = 0;
}

Fish* FishSystem::find(uint32_t id)
{
    for (Fish& f : m_fish)
        if (f.id == id)
            return &f;
    return nullptr;
}

uint32_t FishSystem::takeStrike()
{
    const uint32_t s = m_strike;
    m_strike = 0;
    return s;
}

void FishSystem::remove(uint32_t id)
{
    m_fish.erase(std::remove_if(m_fish.begin(), m_fish.end(), [&](const Fish& f) { return f.id == id; }), m_fish.end());
}

void FishSystem::splash(glm::vec3 p, float strength)
{
    for (Fish& f : m_fish) {
        if (f.state == FishState::Hooked || f.state == FishState::Landed)
            continue;
        const float d = glm::distance(f.position, p);
        // A fish following a lure isn't put off by that lure's own little splash.
        if (d < 2.0f + 6.0f * strength && !(f.state == FishState::Follow && strength < 0.4f)) {
            f.state = FishState::Flee;
            f.timer = 1.2f + 1.2f * strength;
            glm::vec3 away = f.position - p;
            away.y = 0.0f;
            const float l = glm::length(away);
            away = l > 0.01f ? away / l : glm::vec3(std::sin(f.yaw), 0.0f, std::cos(f.yaw));
            f.velocity = away * (1.2f + f.cm * 0.02f);
            f.targetDepth += 0.8f;
        }
    }
}

uint32_t FishSystem::spawn(const World& world, FishKind kind, glm::vec3 p, float cm)
{
    const FishInfo& info = fishInfo(kind);
    Fish f;
    f.id = m_nextId++;
    f.kind = kind;
    f.cm = cm > 0.0f ? cm : randRange(info.minCm, glm::mix(info.minCm, info.maxCm, 0.6f));
    f.kg = fishWeightKg(kind, f.cm);
    float surface = kWaterLevel;
    watersAt(world, glm::vec2(p.x, p.z), &surface);
    const float depth = std::max(0.3f, surface - world.island().heightAt(glm::vec2(p.x, p.z)));
    f.targetDepth = std::min(info.prefDepth * randRange(0.6f, 1.2f), depth - 0.15f);
    f.position = glm::vec3(p.x, surface - std::clamp(f.targetDepth, 0.2f, depth), p.z);
    f.previous = f.position;
    f.yaw = randRange(0.0f, glm::two_pi<float>());
    f.timer = randRange(1.0f, 5.0f);
    f.tailPhase = randRange(0.0f, 6.28f);
    m_fish.push_back(f);
    return f.id;
}

void FishSystem::populate(const World& world, glm::vec3 player, float dayOfYear)
{
    int free = maxFish;
    for (const Fish& f : m_fish)
        if (f.state != FishState::Landed)
            --free;
    for (int tries = 0; tries < 8 && free > 0; ++tries) {
        const float a = randRange(0.0f, glm::two_pi<float>());
        const float r = randRange(8.0f, radius);
        const glm::vec2 p(player.x + std::sin(a) * r, player.z + std::cos(a) * r);
        float surface = kWaterLevel;
        const uint8_t waters = watersAt(world, p, &surface);
        if (waters == WaterNone)
            continue;
        const float depth = surface - world.island().heightAt(p);
        if (depth < 0.45f)
            continue;
        const float tempC = waterTempC(waters, dayOfYear);
        waterC = tempC;
        // Which kind: where it lives, how common, how it likes this water and depth.
        float weights[kFishKindCount];
        float total = 0.0f;
        for (int k = 0; k < kFishKindCount; ++k) {
            const FishInfo& info = kFish[k];
            float w = (info.waters & waters) ? kAbundance[k] : 0.0f;
            if (w > 0.0f) {
                if (tempC < info.coldC - 8.0f || tempC > info.warmC + 6.0f)
                    w *= 0.25f; // out of its comfort: few about in the shallows
                if (info.prefDepth > depth * 2.5f && info.prefDepth > 4.0f)
                    w *= 0.15f; // a deep-water fish in the shallows
            }
            weights[k] = w;
            total += w;
        }
        if (total <= 0.0f)
            continue;
        float pick = rand01() * total;
        int kind = 0;
        for (; kind < kFishKindCount - 1; ++kind) {
            pick -= weights[kind];
            if (pick <= 0.0f)
                break;
        }
        const FishInfo& info = kFish[kind];
        const int count = info.schools ? std::min(free, 3 + int(rand01() * 6.0f)) : 1;
        uint32_t leader = 0;
        for (int n = 0; n < count; ++n) {
            const glm::vec2 q = p + glm::vec2(randRange(-1.2f, 1.2f), randRange(-1.2f, 1.2f));
            if (watersAt(world, q) == WaterNone)
                continue;
            // Most are a fair size, a few are big; one in a few hundred is a fish of a lifetime.
            const float u = std::pow(rand01(), 1.7f);
            float cm = glm::mix(info.minCm, info.maxCm, u);
            const bool legend = !info.schools && rand01() < 0.003f;
            if (legend)
                cm = glm::mix(info.maxCm, info.recordCm, randRange(0.7f, 0.98f));
            if (leader) // school fish run the same size
                cm = glm::mix(cm, find(leader)->cm, 0.7f);
            const uint32_t id = spawn(world, FishKind(kind), glm::vec3(q.x, surface, q.y), cm);
            Fish* f = find(id);
            f->legend = legend;
            if (leader) {
                f->leader = leader;
                f->state = FishState::School;
            } else {
                leader = info.schools ? id : 0;
            }
            --free;
        }
    }
}

void FishSystem::think(const World& world, Fish& f, float hour, const LureState& lure, float dt)
{
    const FishInfo& info = fishInfo(f.kind);
    const float bodyLen = f.cm * 0.01f;
    const float cruise = 0.25f + bodyLen * 0.6f;
    glm::vec3 want(0.0f);
    f.timer -= dt;
    const glm::vec3 fwd(std::sin(f.yaw), 0.0f, std::cos(f.yaw));
    switch (f.state) {
    case FishState::Cruise:
        if (f.timer <= 0.0f) {
            f.yaw += randRange(-1.2f, 1.2f);
            f.timer = randRange(2.5f, 8.0f);
            f.beat = randRange(0.2f, 0.7f);
            f.targetDepth = std::max(0.3f, info.prefDepth * randRange(0.5f, 1.3f));
        }
        want = fwd * cruise * (0.4f + f.beat);
        break;
    case FishState::School: {
        const Fish* lead = find(f.leader);
        if (!lead || lead->state == FishState::Hooked || lead->state == FishState::Landed) {
            f.state = FishState::Cruise;
            f.leader = 0;
            break;
        }
        // Keep a spot in the school: beside and behind the leader, by id.
        const float a = float(f.id % 7) * 0.9f;
        const glm::vec3 lf(std::sin(lead->yaw), 0.0f, std::cos(lead->yaw));
        const glm::vec3 side(lf.z, 0.0f, -lf.x);
        const glm::vec3 spot = lead->position - lf * (0.25f + 0.12f * float(f.id % 3)) + side * std::sin(a) * 0.5f +
                               glm::vec3(0.0f, std::cos(a) * 0.15f, 0.0f);
        glm::vec3 to = spot - f.position;
        want = lead->velocity + to * 1.2f;
        f.targetDepth = lead->targetDepth;
        if (lead->state == FishState::Flee) {
            f.state = FishState::Flee;
            f.timer = lead->timer;
            f.velocity = lead->velocity;
        }
        break;
    }
    case FishState::Flee:
        want = glm::length(f.velocity) > 0.05f ? glm::normalize(glm::vec3(f.velocity.x, 0.0f, f.velocity.z)) * cruise * 4.0f : fwd;
        if (f.timer <= 0.0f) {
            f.state = f.leader ? FishState::School : FishState::Cruise;
            f.timer = randRange(2.0f, 5.0f);
        }
        break;
    case FishState::Follow: {
        if (!lure.inWater || lure.hooked) {
            f.state = FishState::Cruise;
            f.timer = 3.0f;
            break;
        }
        glm::vec3 to = lure.position - f.position;
        const float d = glm::length(to);
        // Trail it a body length back, nosing in.
        const glm::vec3 dir = d > 0.01f ? to / d : fwd;
        want = lure.velocity + dir * std::max(0.0f, d - bodyLen * 0.6f) * 1.6f;
        // Moving lures (spinners, plugs, spoons) get their interest when they move;
        // a worm or cut bait when it's left still. A jig when it hops.
        const float speed = glm::length(lure.velocity);
        const bool still = lure.lure == LureWorm || lure.lure == LureCutbait;
        const float lively = still ? (speed < 0.15f ? 1.0f : 0.3f) : lure.lure == LureJig ? std::min(1.0f, std::abs(lure.velocity.y) * 3.0f + 0.3f)
                                                                                        : std::clamp(speed / 0.6f, 0.0f, 1.0f);
        f.interest += dt * (feedingChance(f.kind, hour, waterC, lure.lure) * lively - 0.15f);
        if (f.interest > 1.0f) {
            f.state = FishState::Strike;
            f.timer = 1.2f;
        } else if (f.interest < -0.4f || f.timer <= 0.0f || d > 9.0f) {
            f.state = FishState::Cruise; // lost interest, turns away
            f.timer = 6.0f;
            f.yaw += glm::pi<float>() * randRange(0.6f, 1.4f);
        }
        break;
    }
    case FishState::Strike: {
        glm::vec3 to = lure.position - f.position;
        const float d = glm::length(to);
        want = d > 0.01f ? to / d * (cruise * 5.0f) : fwd;
        if (d < 0.12f + bodyLen * 0.15f && lure.inWater && !lure.hooked) {
            m_strike = f.id; // the game decides whether the hook's set in time
            f.timer = 1.0f;
            f.state = FishState::Follow;
            f.interest = 0.6f; // mouthing it
        } else if (f.timer <= 0.0f || !lure.inWater) {
            f.state = FishState::Cruise;
            f.timer = 4.0f;
        }
        break;
    }
    case FishState::Hooked: {
        // Runs this way and that, away from the angler, strong when fresh (Fishing
        // holds it on the line). Jumpers leap clear while they've got fight in them.
        if (f.timer <= 0.0f) {
            f.timer = randRange(1.5f, 4.5f) * (0.5f + f.stamina);
            const float a = randRange(-1.5f, 1.5f);
            const glm::vec3 away = f.run; // Fishing points it away from the angler when it's hooked
            const float c = std::cos(a), s = std::sin(a);
            f.run = glm::vec3(away.x * c - away.z * s, 0.0f, away.x * s + away.z * c);
            if (glm::length(f.run) < 0.01f)
                f.run = fwd;
            f.run = glm::normalize(f.run);
            if (info.jumper && f.stamina > 0.35f && f.jump <= 0.0f && rand01() < 0.35f)
                f.jump = 0.7f + bodyLen * 0.2f;
            f.beat = randRange(0.6f, 1.0f);
        }
        want = f.run * (0.4f + 2.2f * f.stamina * f.beat) * (0.6f + bodyLen * 0.5f) * info.power;
        f.targetDepth = f.stamina > 0.3f ? info.prefDepth * 0.7f : 0.15f; // comes up when it's beaten
        break;
    }
    case FishState::Landed:
        return;
    }
    // Notice a lure going by.
    if ((f.state == FishState::Cruise || f.state == FishState::School) && lure.inWater && !lure.hooked) {
        const float d = glm::distance(lure.position, f.position);
        const float sense = 3.0f + bodyLen * 5.0f;
        if (d < sense) {
            const float keen = feedingChance(f.kind, hour, waterC, lure.lure);
            if (keen > 0.0f && rand01() < keen * dt * 0.6f) {
                f.state = FishState::Follow;
                f.timer = randRange(4.0f, 12.0f);
                f.interest = 0.0f;
            }
        }
    }

    // Swim: ease toward the wanted velocity, stay in the water, off the bottom.
    float surface = kWaterLevel;
    const glm::vec2 here(f.position.x, f.position.z);
    const uint8_t waters = watersAt(world, here, &surface);
    const float bottom = world.island().heightAt(here);
    const glm::vec2 ahead = here + glm::vec2(want.x, want.z) * 1.5f + glm::vec2(fwd.x, fwd.z) * bodyLen;
    float aheadSurface = kWaterLevel;
    const bool aheadWet = watersAt(world, ahead, &aheadSurface) != WaterNone &&
                          aheadSurface - world.island().heightAt(ahead) > 0.3f;
    if (!aheadWet && f.state != FishState::Strike && f.state != FishState::Hooked) {
        want = -want * 0.5f + glm::vec3(-fwd.x, 0.0f, -fwd.z) * cruise; // shallows ahead: turn back
        if (f.state == FishState::Cruise)
            f.yaw += glm::pi<float>() * randRange(0.5f, 1.0f) * dt * 3.0f;
    }
    const float depthHere = std::max(0.2f, surface - bottom);
    const float wantY = surface - std::clamp(f.targetDepth, 0.12f, std::max(0.12f, depthHere - 0.12f));
    if (f.state != FishState::Follow && f.state != FishState::Strike)
        want.y = (wantY - f.position.y) * 0.8f;
    const float accel = (f.state == FishState::Flee || f.state == FishState::Strike ? 9.0f : 2.5f) * (0.6f + info.power * 0.4f);
    glm::vec3 dv = want - f.velocity;
    const float l = glm::length(dv);
    if (l > accel * dt)
        dv *= accel * dt / l;
    f.velocity += dv;
    if (f.jump > 0.0f) {
        // In the air: thrown clear, falls back with a splash.
        f.jump -= dt;
        f.velocity.y -= 9.8f * dt;
        if (f.position.y < surface && f.velocity.y < 0.0f && f.jump < 0.6f)
            f.jump = 0.0f;
        else if (f.position.y < surface + 0.05f && f.jump > 0.5f)
            f.velocity.y = std::max(f.velocity.y, 3.0f + glm::length(glm::vec2(f.velocity.x, f.velocity.z)) * 0.3f);
    }
    f.position += f.velocity * dt;
    if (f.jump <= 0.0f)
        f.position.y = std::clamp(f.position.y, std::min(bottom + 0.08f, surface - 0.05f), surface - 0.05f);
    (void)waters;
    const glm::vec2 hv(f.velocity.x, f.velocity.z);
    const float hs = glm::length(hv);
    if (hs > 0.03f) {
        const float targetYaw = std::atan2(hv.x, hv.y);
        float d = targetYaw - f.yaw;
        d = std::remainder(d, glm::two_pi<float>());
        f.yaw += d * std::min(1.0f, dt * 5.0f);
    }
    f.pitch = std::atan2(f.velocity.y, std::max(hs, 0.05f)) * 0.6f;
    // The tail beats faster the harder it swims (a few beats a second cruising).
    const float speed = glm::length(f.velocity);
    f.tailPhase += dt * (2.0f + speed / std::max(bodyLen, 0.1f) * 2.2f);
    f.roll = glm::mix(f.roll, f.state == FishState::Hooked && f.stamina < 0.15f ? 1.3f : 0.0f, std::min(1.0f, dt * 2.0f));
}

std::vector<FishSystem::Plop> FishSystem::takePlops()
{
    std::vector<Plop> p;
    p.swap(m_plops);
    return p;
}

uint32_t FishSystem::spawnHerp(const World& world, HerpKind kind, glm::vec2 p, glm::vec2 water)
{
    Herp h;
    h.id = m_nextId++;
    h.kind = kind;
    h.state = herpInfo(kind).turtle ? HerpState::Bask : HerpState::Sit;
    h.position = glm::vec3(p.x, world.island().heightAt(p), p.y);
    h.previous = h.home = h.position;
    h.water = glm::length(water) > 0.01f ? glm::normalize(water) : glm::vec2(0.0f, 1.0f);
    h.yaw = std::atan2(h.water.x, h.water.y) + randRange(-0.5f, 0.5f);
    h.size = randRange(0.8f, 1.15f);
    h.timer = randRange(2.0f, 10.0f);
    m_herps.push_back(h);
    return h.id;
}

void FishSystem::populateHerps(const World& world, glm::vec3 player, float hour)
{
    int frogs = 0, turtles = 0;
    for (const Herp& h : m_herps)
        (herpInfo(h.kind).turtle ? turtles : frogs)++;
    const bool day = hour < 0.0f || (hour > 9.0f && hour < 17.5f);
    for (int tries = 0; tries < 6 && (frogs < maxFrogs || (turtles < maxTurtles && day)); ++tries) {
        const float a = randRange(0.0f, glm::two_pi<float>());
        const float r = randRange(10.0f, radius);
        const glm::vec2 p(player.x + std::sin(a) * r, player.z + std::cos(a) * r);
        if (watersAt(world, p) != WaterNone)
            continue;
        // A bank: dry here, water a step away, and only a little above it.
        glm::vec2 waterDir(0.0f);
        uint8_t waters = 0;
        float surface = kWaterLevel;
        for (int k = 0; k < 8 && !waters; ++k) {
            const float b = float(k) / 8.0f * glm::two_pi<float>();
            const glm::vec2 d(std::sin(b), std::cos(b));
            waters = watersAt(world, p + d * 1.2f, &surface);
            if (waters)
                waterDir = d;
        }
        if (!waters || (waters & WaterSea && !(waters & WaterMarsh)) || world.island().heightAt(p) - surface > 0.8f)
            continue; // no frogs or turtles on the salt beach
        const float waterC = waterTempC(waters, m_day);
        const bool turtle = turtles < maxTurtles && day && rand01() < 0.4f && !(waters & (WaterStream | WaterTarn));
        HerpKind kind;
        if (turtle)
            kind = rand01() < 0.65f ? HerpKind::PaintedTurtle : HerpKind::Slider;
        else {
            if (frogs >= maxFrogs)
                continue;
            const float u = rand01();
            kind = u < 0.3f ? HerpKind::Bullfrog : u < 0.75f ? HerpKind::GreenFrog : HerpKind::LeopardFrog;
        }
        if (waterC < herpInfo(kind).minWaterC)
            continue; // still buried in the mud for the winter
        const int n = turtle ? 1 + int(rand01() * 3.0f) : 1; // turtles bask in a row on the same bank
        for (int i = 0; i < n; ++i) {
            const glm::vec2 side(waterDir.y, -waterDir.x);
            spawnHerp(world, kind, p + side * (float(i) * 0.35f), waterDir);
            (turtle ? turtles : frogs)++;
        }
    }
}

void FishSystem::stepHerp(const World& world, Herp& h, glm::vec3 player, float hour, float dt)
{
    const HerpInfo& info = herpInfo(h.kind);
    const float d = glm::length(glm::vec2(player.x - h.position.x, player.z - h.position.z));
    const glm::vec3 w(h.water.x, 0.0f, h.water.y);
    h.timer -= dt;
    h.legs = std::max(0.0f, h.legs - dt * 3.0f);
    float surface = kWaterLevel;
    const bool wet = watersAt(world, glm::vec2(h.position.x, h.position.z), &surface) != WaterNone;
    switch (h.state) {
    case HerpState::Sit:
    case HerpState::Bask:
        if (d < info.spook * (info.turtle ? 1.0f : 1.0f)) {
            if (info.turtle) {
                h.state = HerpState::Slide;
                h.timer = 2.0f;
            } else {
                // The frog's "eep!" and a long leap for the water.
                h.state = HerpState::Hop;
                h.velocity = w * (2.0f + info.length * 6.0f) + glm::vec3(0.0f, 2.4f, 0.0f);
                h.legs = 1.0f;
                h.yaw = std::atan2(w.x, w.z);
            }
        }
        // Frogs call through warm nights in spring and early summer.
        if (!info.turtle && h.state == HerpState::Sit) {
            const bool night = hour >= 0.0f && (hour > 20.5f || hour < 4.5f);
            const bool season = m_day < 0.0f || (m_day > 95.0f && m_day < 225.0f);
            if (night && season && h.timer <= 0.0f) {
                h.calling = h.kind == HerpKind::Bullfrog ? 1.2f : 0.5f;
                h.timer = randRange(3.0f, 14.0f);
            }
        }
        h.calling = std::max(0.0f, h.calling - dt);
        break;
    case HerpState::Hop:
        h.velocity.y -= 9.8f * dt;
        h.position += h.velocity * dt;
        if (wet && h.position.y <= surface) {
            m_plops.push_back({glm::vec3(h.position.x, surface, h.position.z), info.length, false});
            h.state = HerpState::Swim;
            h.timer = randRange(3.0f, 7.0f);
            h.velocity = w * 0.45f + glm::vec3(0.0f, -0.3f, 0.0f);
        } else if (!wet && h.position.y <= world.island().heightAt(glm::vec2(h.position.x, h.position.z)) && h.velocity.y < 0.0f) {
            h.position.y = world.island().heightAt(glm::vec2(h.position.x, h.position.z));
            h.state = HerpState::Sit; // short: hops again next step if you're still close
        }
        break;
    case HerpState::Slide: {
        h.position += w * 0.6f * dt;
        if (wet) {
            m_plops.push_back({glm::vec3(h.position.x, surface, h.position.z), info.length, true});
            h.state = HerpState::Swim;
            h.timer = randRange(5.0f, 10.0f);
            h.velocity = w * 0.3f + glm::vec3(0.0f, -0.25f, 0.0f);
        } else {
            h.position.y = world.island().heightAt(glm::vec2(h.position.x, h.position.z));
            if (h.timer <= 0.0f) // stuck: just go in
                h.position += w * 0.6f;
        }
        break;
    }
    case HerpState::Swim:
        h.legs = 0.5f + 0.5f * std::sin(h.timer * 9.0f);
        h.position += h.velocity * dt;
        h.position.y = std::clamp(h.position.y, world.island().heightAt(glm::vec2(h.position.x, h.position.z)) + 0.03f, surface - 0.25f);
        if (h.timer <= 0.0f) {
            h.state = HerpState::Float;
            h.timer = randRange(20.0f, 60.0f);
        }
        break;
    case HerpState::Float:
        // Up at the surface, just the eyes (or a turtle's head) showing, drifting.
        h.position.y = glm::mix(h.position.y, surface - (info.turtle ? 0.06f : 0.025f), std::min(1.0f, dt * 2.0f));
        h.position += w * 0.02f * std::sin(h.timer) * dt;
        if (d < info.spook * 0.6f) { // too close again: under
            h.state = HerpState::Swim;
            h.timer = 3.0f;
            h.velocity = glm::normalize(glm::vec3(h.position.x - player.x, 0.0f, h.position.z - player.z) + glm::vec3(0.001f)) * 0.4f -
                         glm::vec3(0.0f, 0.3f, 0.0f);
        } else if (h.timer <= 0.0f && d > info.spook * 2.5f) {
            // The coast is clear: back out on its spot.
            h.position = h.home;
            h.state = info.turtle ? HerpState::Bask : HerpState::Sit;
            h.timer = randRange(5.0f, 15.0f);
        }
        break;
    }
}

void FishSystem::step(const World& world, glm::vec3 player, float hour, float dayOfYear, const LureState& lure, float dt)
{
    m_hour = hour;
    m_day = dayOfYear;
    if (!enabled) {
        m_fish.clear();
        m_herps.clear();
        return;
    }
    m_populateTimer -= dt;
    if (m_populateTimer <= 0.0f) {
        m_populateTimer = 0.7f;
        // Drift the far ones out of the list.
        m_fish.erase(std::remove_if(m_fish.begin(), m_fish.end(),
                                    [&](const Fish& f) {
                                        return f.state != FishState::Hooked && f.state != FishState::Landed &&
                                               glm::length(glm::vec2(f.position.x - player.x, f.position.z - player.z)) > radius * 1.4f;
                                    }),
                     m_fish.end());
        populate(world, player, dayOfYear);
        m_herps.erase(std::remove_if(m_herps.begin(), m_herps.end(),
                                     [&](const Herp& h) {
                                         return glm::length(glm::vec2(h.position.x - player.x, h.position.z - player.z)) > radius * 1.4f;
                                     }),
                      m_herps.end());
        populateHerps(world, player, hour);
        if (dayOfYear >= 0.0f) {
            float surface;
            const uint8_t w = watersAt(world, glm::vec2(player.x, player.z), &surface);
            if (w != WaterNone)
                waterC = waterTempC(w, dayOfYear);
        }
    }
    if (lure.splash > 0.0f)
        splash(lure.position, lure.splash);
    for (Fish& f : m_fish) {
        f.previous = f.position;
        think(world, f, hour, lure, dt);
    }
    for (Herp& h : m_herps) {
        h.previous = h.position;
        stepHerp(world, h, player, hour, dt);
    }
}

} // namespace sandbox::wildlife
