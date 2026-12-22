#include "WeatherSystem.h"
#include "Breath.h"
#include "Seasons.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/glm.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::weather {

namespace {

constexpr float kPi = 3.14159265f;

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float hash2(int x, int y, uint32_t salt)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

float noise2(glm::vec2 p, uint32_t salt = 0)
{
    const glm::vec2 f = glm::floor(p), t = p - f;
    const glm::vec2 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), y = int(f.y);
    const float a = hash2(x, y, salt), b = hash2(x + 1, y, salt), c = hash2(x, y + 1, salt), d = hash2(x + 1, y + 1, salt);
    return glm::mix(glm::mix(a, b, u.x), glm::mix(c, d, u.x), u.y);
}

// A compass bearing the wind blows FROM (0 north, 90 east) -> the way it
// blows, in world x (east) / z (south).
glm::vec2 fromBearing(float degrees)
{
    const float toward = (degrees + 180.0f) * kPi / 180.0f;
    return {std::sin(toward), -std::cos(toward)};
}

glm::vec2 perp(glm::vec2 v) { return {-v.y, v.x}; }

uint32_t pcg(uint64_t& state)
{
    const uint64_t old = state;
    state = old * 6364136223846793005ULL + 1442695040888963407ULL;
    const auto x = uint32_t(((old >> 18u) ^ old) >> 27u);
    const auto rot = uint32_t(old >> 59u);
    return (x >> rot) | (x << ((32u - rot) & 31u));
}

} // namespace

// ---- The regimes ------------------------------------------------------------

struct WeatherSystem::RegimeInfo {
    const char* name;
    float cover, stratus, towering, cloudBase; // the sky between cells
    float bgRain;          // mm/h of widespread rain (in patches)
    float fog;             // 0..1 in the lowlands at dawn
    float windFrom, windSpeed; // bearing (deg, from) and m/s
    float minHours, maxHours;  // how long it lasts (weather hours)
};

const WeatherSystem::RegimeInfo& WeatherSystem::info(Regime r)
{
    // Kaskaw's prevailing wind is westerly (Chicago: ~280 deg, 4.5 m/s average);
    // ahead of fronts it backs to the south-west, lake effect needs a north-easterly,
    // a tropical storm comes up from the south sea.
    static const RegimeInfo table[] = {
        {"fair", 0.32f, 0.0f, 0.0f, 1500.0f, 0.0f, 0.0f, 255.0f, 4.0f, 6.0f, 20.0f},
        {"overcast", 0.92f, 0.85f, 0.0f, 850.0f, 0.0f, 0.1f, 280.0f, 5.0f, 3.0f, 10.0f},
        {"showery", 0.55f, 0.15f, 0.25f, 1100.0f, 0.0f, 0.0f, 270.0f, 6.0f, 3.0f, 8.0f},
        {"rainy", 0.97f, 0.9f, 0.05f, 480.0f, 2.2f, 0.25f, 215.0f, 7.0f, 2.0f, 6.0f},
        {"thunderstorms", 0.5f, 0.05f, 0.45f, 1250.0f, 0.0f, 0.0f, 240.0f, 5.0f, 3.0f, 6.0f},
        {"squall", 0.6f, 0.1f, 0.5f, 1100.0f, 0.0f, 0.0f, 275.0f, 8.0f, 1.0f, 2.0f},
        {"fog", 0.75f, 0.95f, 0.0f, 150.0f, 0.0f, 0.95f, 180.0f, 1.5f, 2.0f, 7.0f},
        {"lake effect", 0.75f, 0.5f, 0.15f, 700.0f, 0.0f, 0.1f, 40.0f, 9.0f, 6.0f, 18.0f},
        {"tropical", 0.9f, 0.6f, 0.3f, 600.0f, 0.5f, 0.2f, 160.0f, 9.0f, 8.0f, 14.0f},
        {"blizzard", 1.0f, 0.95f, 0.05f, 400.0f, 4.5f, 0.3f, 315.0f, 14.0f, 4.0f, 12.0f},
    };
    return table[int(r)];
}

const char* regimeName(Regime r)
{
    static const char* names[] = {"Fair", "Overcast", "Showery", "Rainy", "Thunderstorms", "Squall line", "Fog", "Lake effect", "Tropical storm", "Blizzard"};
    return int(r) < int(Regime::Count) ? names[int(r)] : "?";
}

bool regimeFromName(const std::string& name, Regime& out)
{
    std::string n;
    for (char c : name)
        if (std::isalnum(static_cast<unsigned char>(c)))
            n += char(std::tolower(static_cast<unsigned char>(c)));
    struct Alias { const char* key; Regime r; };
    static const Alias aliases[] = {
        {"fair", Regime::Fair}, {"clear", Regime::Fair}, {"sunny", Regime::Fair},
        {"overcast", Regime::Overcast}, {"cloudy", Regime::Overcast},
        {"showery", Regime::Showery}, {"showers", Regime::Showery},
        {"rainy", Regime::Rainy}, {"rain", Regime::Rainy}, {"front", Regime::Rainy},
        {"thunderstorms", Regime::Thunderstorms}, {"thunder", Regime::Thunderstorms}, {"storm", Regime::Thunderstorms}, {"storms", Regime::Thunderstorms},
        {"squall", Regime::Squall}, {"squallline", Regime::Squall}, {"derecho", Regime::Squall},
        {"fog", Regime::Fog}, {"foggy", Regime::Fog},
        {"lakeeffect", Regime::LakeEffect}, {"lake", Regime::LakeEffect},
        {"tropical", Regime::Tropical}, {"tropicalstorm", Regime::Tropical}, {"hurricane", Regime::Tropical},
        // Winter: the same fronts and bands snow when it is cold enough.
        {"snow", Regime::Rainy}, {"snowy", Regime::Rainy}, {"snowstorm", Regime::Rainy}, {"flurries", Regime::Showery},
        {"blizzard", Regime::Blizzard}, {"whiteout", Regime::Blizzard},
    };
    for (const Alias& a : aliases)
        if (n == a.key) {
            out = a.r;
            return true;
        }
    return false;
}

const char* cellKindName(CellKind k)
{
    static const char* names[] = {"shower", "thunderstorm", "supercell", "lake band", "front", "squall line", "tropical storm"};
    return int(k) < int(CellKind::Count) ? names[int(k)] : "?";
}

glm::vec2 Cell::updraft() const
{
    const glm::vec2 d = glm::length(vel) > 0.01f ? glm::normalize(vel) : glm::vec2(1.0f, 0.0f);
    const glm::vec2 right(-d.y, d.x);
    return pos + (-0.3f * d + 0.18f * right) * radius;
}

float Cell::strength() const
{
    // Cumulus stage (towers growing, little rain) -> mature (heaviest rain,
    // lightning, the gust front) -> dissipating (light rain under the anvil).
    const float t = age / std::max(life, 1.0f);
    if (t <= 0.0f || t >= 1.0f)
        return 0.0f;
    if (kind == CellKind::Tropical || line())
        return smooth(0.0f, 0.12f, t) * (1.0f - smooth(0.8f, 1.0f, t));
    return smooth(0.0f, 0.25f, t) * (1.0f - smooth(0.6f, 1.0f, t));
}

// ---- Set-up, geography -------------------------------------------------------

WeatherSystem::WeatherSystem(uint64_t seed, Geography geo)
    : m_seed(seed), m_rng(seed * 0x9E3779B97F4A7C15ULL + 0x5EA7E5ULL), m_geo(std::move(geo))
{
    m_ground.resize(kTiles * kTiles);
    rand();
    m_regimeLen = 3600.0f * range(info(m_regime).minHours, info(m_regime).maxHours);
    m_regimeAge = m_regimeLen * range(0.1f, 0.6f);
    m_next = m_regime;
}

uint32_t WeatherSystem::rand() { return pcg(m_rng); }

bool WeatherSystem::inLake(glm::vec2 p) const
{
    if (m_geo.inLake)
        return m_geo.inLake(p);
    return p.x > 1050.0f && p.x < 5200.0f && p.y > -7800.0f && p.y < 2700.0f;
}

float WeatherSystem::shore(glm::vec2 p) const
{
    if (m_geo.shoreDistance)
        return m_geo.shoreDistance(p);
    const float h = m_geo.halfSize;
    float d = std::min(std::min(p.x + h, h - p.x), std::min(p.y + h, h - p.y)) - 300.0f;
    if (inLake(p))
        d = -std::min(std::min(p.x - 1050.0f, 5200.0f - p.x), std::min(p.y + 7800.0f, 2700.0f - p.y));
    else
        d = std::min(d, std::max(std::max(1050.0f - p.x, p.x - 5200.0f), std::max(-7800.0f - p.y, p.y - 2700.0f)));
    return d;
}

float WeatherSystem::mountains(glm::vec2 p) const
{
    if (m_geo.mountains)
        return m_geo.mountains(p);
    return smooth(-3000.0f, -5500.0f, p.x);
}

// ---- Climate (winter S1) -----------------------------------------------------

namespace {
// Shy Town's normal daily mean temperature (C) by month, after Chicago's
// 1991-2020 normals (January 31.6 F high / 18.8 F low, NWS Chicago), and the
// normal half day-night swing. Indexed by month, centred mid-month.
constexpr float kMeanC[12] = {-3.8f, -2.0f, 3.4f, 9.4f, 15.3f, 20.8f, 23.6f, 22.7f, 18.6f, 11.9f, 5.0f, -0.9f};
constexpr float kSwingC[12] = {3.5f, 3.9f, 4.4f, 5.2f, 5.6f, 5.6f, 5.3f, 5.2f, 5.6f, 5.4f, 4.3f, 3.6f};
// Summer S10: Chicago's mean monthly dew point (C; O'Hare normals) and Lake
// Michigan's surface off the city (C; NOAA GLERL near-shore averages).
constexpr float kDewC[12] = {-9.0f, -7.8f, -3.3f, 1.7f, 7.8f, 13.9f, 17.2f, 17.2f, 12.8f, 5.6f, 0.0f, -6.1f};
constexpr float kLakeC[12] = {2.5f, 1.5f, 2.0f, 4.0f, 8.0f, 14.0f, 20.0f, 22.0f, 19.5f, 14.5f, 9.5f, 5.5f};
constexpr float kMidDay[12] = {15.0f, 45.0f, 74.0f, 105.0f, 135.0f, 166.0f, 196.0f, 227.0f, 258.0f, 288.0f, 319.0f, 349.0f};

float yearCurve(const float* table, float day)
{
    day = std::fmod(std::fmod(day, 365.0f) + 365.0f, 365.0f);
    int hi = 0;
    while (hi < 12 && kMidDay[hi] <= day)
        ++hi;
    const int lo = (hi + 11) % 12;
    hi %= 12;
    float span = kMidDay[hi] - kMidDay[lo];
    float t = day - kMidDay[lo];
    if (span <= 0.0f)
        span += 365.0f;
    if (t < 0.0f)
        t += 365.0f;
    const float u = std::clamp(t / span, 0.0f, 1.0f);
    const float e = u * u * (3.0f - 2.0f * u);
    return table[lo] + (table[hi] - table[lo]) * e;
}

int monthOfDay(float day)
{
    static const int starts[13] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
    const int d = std::clamp(int(day), 0, 364);
    int m = 0;
    while (m < 11 && d >= starts[m + 1])
        ++m;
    return m + 1;
}
} // namespace

float WeatherSystem::normalTemperature(float dayOfYear) { return yearCurve(kMeanC, dayOfYear); }
float WeatherSystem::normalDewPoint(float dayOfYear) { return yearCurve(kDewC, dayOfYear); }
float WeatherSystem::lakeSurfaceTemperature(float dayOfYear) { return yearCurve(kLakeC, dayOfYear); }

float WeatherSystem::relativeHumidity(float t, float dew)
{
    // Magnus over water: e = 6.112 exp(17.62 T / (243.12 + T)).
    auto e = [](float x) { return std::exp(17.62f * x / (243.12f + x)); };
    return std::clamp(e(std::min(dew, t)) / e(t), 0.02f, 1.0f);
}

float WeatherSystem::heatIndex(float t, float rh)
{
    const float f = t * 1.8f + 32.0f;
    const float r = std::clamp(rh, 0.0f, 1.0f) * 100.0f;
    // The simple form first (Steadman); the full regression only where it applies.
    float hi = 0.5f * (f + 61.0f + (f - 68.0f) * 1.2f + r * 0.094f);
    if ((hi + f) * 0.5f >= 80.0f) {
        hi = -42.379f + 2.04901523f * f + 10.14333127f * r - 0.22475541f * f * r - 0.00683783f * f * f - 0.05481717f * r * r +
             0.00122874f * f * f * r + 0.00085282f * f * r * r - 0.00000199f * f * f * r * r;
        if (r < 13.0f && f >= 80.0f && f <= 112.0f)
            hi -= (13.0f - r) / 4.0f * std::sqrt((17.0f - std::abs(f - 95.0f)) / 17.0f);
        else if (r > 85.0f && f >= 80.0f && f <= 87.0f)
            hi += (r - 85.0f) / 10.0f * ((87.0f - f) / 5.0f);
    }
    if (f < 80.0f)
        return t;
    return (hi - 32.0f) / 1.8f;
}

float WeatherSystem::grassGreen() const
{
    // Cool-season grass grows above ~5 C soil: the last fortnight's mean air
    // temperature (the normal, nudged by this spell's anomaly) is the switch.
    const float lately = normalTemperature(m_day - 12.0f) + 0.5f * m_anomaly;
    return smooth(3.5f, 11.0f, lately);
}

float WeatherSystem::freezeThawOdds(float mean, float swing)
{
    // A day's mean wanders about the normal by ~4.5 C (Chicago's winter
    // day-to-day spread); it is a freeze-thaw day when the low is under 0 and
    // the high over it, i.e. the mean within the half-swing of 0. The pavement
    // runs a little wider than the air (sun on dark asphalt by day, radiation at
    // night): x1.15.
    const float s = swing * 1.15f, sigma = 4.5f;
    auto phi = [](float x) { return 0.5f * (1.0f + std::erf(x * 0.70710678f)); };
    return phi((s - mean) / sigma) - phi((-s - mean) / sigma);
}

float WeatherSystem::freezeThawCyclesOn(float day, float anomaly)
{
    float sum = 0.0f;
    for (int k = 0; k < 60; ++k) {
        const float d = day - float(k);
        // This spell's anomaly counts fully today, fading for the days before it.
        const float a = anomaly * std::exp(-float(k) / 4.0f);
        sum += freezeThawOdds(yearCurve(kMeanC, d) + a, yearCurve(kSwingC, d)) * std::exp(-float(k) / 20.0f);
    }
    return sum;
}

float WeatherSystem::potholeSeasonOn(float day, float anomaly)
{
    // The cycles loosen it; the potholes come out once it thaws (heavy wheels
    // over a slab with the water gone from under it).
    const float thaw = smooth(-6.0f, 3.0f, normalTemperature(day - 5.0f) + anomaly);
    return smooth(4.0f, 11.0f, freezeThawCyclesOn(day, anomaly)) * thaw;
}

float WeatherSystem::freezeThawCycles() const { return freezeThawCyclesOn(m_day, m_anomaly); }
float WeatherSystem::potholeSeason() const { return potholeSeasonOn(m_day, m_anomaly); }

float WeatherSystem::patchSeasonGuess() const
{
    float best = 0.0f;
    for (int k = 0; k <= 180; k += 3)
        best = std::max(best, potholeSeasonOn(m_day - float(k), 0.0f) - float(k) / 90.0f);
    return best;
}

void WeatherSystem::setMonth(int m)
{
    m = std::clamp(m, 1, 12);
    setDayOfYear(kMidDay[m - 1]);
}

void WeatherSystem::setDayOfYear(float day)
{
    m_day = std::fmod(std::fmod(day, 365.0f) + 365.0f, 365.0f);
    m_month = monthOfDay(m_day);
}

float WeatherSystem::urbanAt(glm::vec2 p) const
{
    if (m_geo.urban)
        return std::clamp(m_geo.urban(p), 0.0f, 1.0f);
    // Rough Shy Town: the lakeside stretch round the middle of the island.
    return smooth(4500.0f, 1500.0f, glm::length(p - glm::vec2(-500.0f, -1500.0f)));
}

float WeatherSystem::coldFactor(float t) const
{
    // Clausius-Clapeyron: air holds ~7% more water per degree. Relative to a
    // 10 C day, a -5 C day's front drops about a third as much (as snow).
    return std::clamp(std::exp(0.07f * (t - 10.0f)), 0.25f, 1.0f);
}

float WeatherSystem::airMassTemperature(float cloudCover) const
{
    float t = yearCurve(kMeanC, m_day) + m_anomaly;
    // The day: coldest just before sunrise (~6 AM), warmest mid afternoon
    // (~3 PM); cloud halves the swing.
    const float swing = yearCurve(kSwingC, m_day) * (1.0f - 0.55f * std::clamp(cloudCover, 0.0f, 1.0f));
    const float phase = (m_hour - 15.0f) / 24.0f * 2.0f * kPi;
    t += swing * (0.75f * std::cos(phase) + 0.25f * std::cos(2.0f * phase));
    // The regime's air mass: arctic air behind a blizzard and over lake bands,
    // mild, moist air ahead of a front.
    {
        const auto off = [](Regime r) {
            switch (r) {
            case Regime::Blizzard: return -6.0f;
            case Regime::LakeEffect: return -3.5f;
            case Regime::Rainy: return 1.0f;
            case Regime::Tropical: return 2.0f;
            default: return 0.0f;
            }
        };
        const float b = m_next == m_regime ? 0.0f : m_blend;
        t += glm::mix(off(m_regime), off(m_next), b);
    }
    return t;
}

float WeatherSystem::dryTemperature(glm::vec3 p3, float cloudCover) const
{
    const glm::vec2 p{p3.x, p3.z};
    float t = airMassTemperature(cloudCover);
    // The lake: never below ~1 C at its surface, it keeps the shore a degree or
    // two milder in winter and cooler on summer days.
    const float sd = shore(p);
    const float lakeside = smooth(3000.0f, 0.0f, std::abs(sd));
    const float mean = yearCurve(kMeanC, m_day);
    if (inLake(p) || sd < 0.0f)
        t = glm::mix(t, std::max(mean + 1.5f, 1.0f), 0.5f);
    else if (mean < 6.0f)
        t += 1.4f * lakeside * smooth(6.0f, 0.0f, mean);
    else
        t -= 1.2f * lakeside * smooth(10.0f, 15.0f, m_hour) * (1.0f - smooth(19.0f, 21.0f, m_hour));
    // The city's heat island: about a degree, most at night.
    const float night = 1.0f - smooth(8.0f, 11.0f, m_hour) * (1.0f - smooth(18.0f, 21.0f, m_hour));
    t += urbanAt(p) * (0.6f + 1.2f * night);
    // Height: 6.5 C per km.
    t -= 0.0065f * std::max(p3.y, 0.0f);
    return t;
}

float WeatherSystem::temperatureAt(glm::vec3 p) const { return at(p).temperature; }

float WeatherSystem::snowLine() const
{
    // Where the season's mean (with today's cold snap or thaw) drops below
    // -1 C, at 6.5 C per km; the Ironbacks keep their small summer caps.
    const float mean = yearCurve(kMeanC, m_day) + 0.5f * m_anomaly;
    return std::clamp((mean + 1.0f) / 0.0065f, -200.0f, 580.0f);
}

void WeatherSystem::stepAnomaly(float dtw)
{
    // Cold snaps and thaws: a smooth wander over days (two octaves of noise on
    // the weather clock, so it needs no random draws and stays deterministic),
    // reaching 5-10 C either way, wider in winter; plus a push (a blizzard's
    // arctic air, the dev menu) that fades over a couple of days.
    const float days = m_clock / 86400.0f;
    const float wander = (noise2(glm::vec2(days / 3.5f, 0.5f), uint32_t(m_seed)) - 0.5f) * 2.0f * 0.75f +
                         (noise2(glm::vec2(days / 1.2f, 7.5f), uint32_t(m_seed >> 7)) - 0.5f) * 2.0f * 0.25f;
    const float sigma = glm::mix(4.0f, 8.0f, smooth(15.0f, -2.0f, yearCurve(kMeanC, m_day)));
    m_push *= std::exp(-std::min(dtw, 3600.0f) / (2.0f * 86400.0f));
    m_anomaly = std::clamp(sigma * wander + m_push, -18.0f, 14.0f);
}

int WeatherSystem::tileOf(glm::vec2 p) const
{
    const float h = m_geo.halfSize;
    const int x = std::clamp(int((p.x + h) / (2.0f * h) * kTiles), 0, kTiles - 1);
    const int z = std::clamp(int((p.y + h) / (2.0f * h) * kTiles), 0, kTiles - 1);
    return z * kTiles + x;
}

// How much of the last 12 km upwind of `p` is lake (0..1): lake effect needs a long fetch.
float WeatherSystem::lakeFetch(glm::vec2 p, glm::vec2 windDir) const
{
    int wet = 0;
    for (int i = 1; i <= 12; ++i)
        wet += inLake(p - windDir * (float(i) * 1000.0f)) ? 1 : 0;
    return float(wet) / 12.0f;
}

glm::vec2 WeatherSystem::prevailingWind() const
{
    const RegimeInfo& a = info(m_regime);
    const RegimeInfo& b = info(m_next);
    const glm::vec2 wa = fromBearing(a.windFrom) * a.windSpeed;
    const glm::vec2 wb = fromBearing(b.windFrom) * b.windSpeed;
    return glm::mix(wa, wb, m_blend);
}

// ---- Stepping -----------------------------------------------------------------

void WeatherSystem::step(float dt, float hourOfDay, glm::vec3 focus)
{
    m_newFlashes.clear();
    for (Flash& f : m_forcedFlashes) {
        f.time = m_clock;
        m_flashes.push_back(f);
        m_newFlashes.push_back(f);
    }
    m_forcedFlashes.clear();
    m_hour = hourOfDay;
    if (frozen || dt <= 0.0f)
        return;
    (void)focus;
    const float dtw = dt * timeScale; // weather seconds
    m_clock += dtw;
    stepRegime(dtw, hourOfDay);
    stepCells(dt, hourOfDay);
    spawnCells(dtw, hourOfDay);
    stepLightning(dt);
    stepAnomaly(dtw);
    m_groundTimer += dt;
    if (m_groundTimer >= 1.0f) {
        stepGround(m_groundTimer * timeScale, hourOfDay);
        m_groundTimer = 0.0f;
    }
}

void WeatherSystem::advance(float seconds, float hourOfDay, glm::vec3 focus)
{
    const bool was = frozen;
    frozen = false;
    // Coarse steps of one game second (8 weather seconds at the default scale).
    const float dt = 1.0f;
    for (float t = 0.0f; t < seconds / std::max(timeScale, 0.01f); t += dt)
        step(dt, hourOfDay, focus);
    frozen = was;
}

void WeatherSystem::stepRegime(float dtw, float hour)
{
    m_regimeAge += dtw;
    if (m_next != m_regime) {
        // Easing into the next regime over about an hour of weather.
        m_blend += dtw / 3600.0f;
        if (m_blend >= 1.0f) {
            m_regime = m_next;
            m_blend = 0.0f;
            m_regimeAge = 0.0f;
            m_regimeLen = 3600.0f * range(info(m_regime).minHours, info(m_regime).maxHours);
            if (m_regime == Regime::Squall || m_regime == Regime::Rainy || m_regime == Regime::Tropical)
                m_spawnDebt = 1.0f; // their system comes in right away
            if (m_regime == Regime::Blizzard)
                m_push = std::min(m_push, -5.0f); // arctic air pours in behind the low
        }
        return;
    }
    if (m_regimeAge >= m_regimeLen) {
        m_next = pickNext(hour);
        m_blend = 0.0f;
        if (m_next == m_regime)
            m_regimeAge = 0.0f, m_regimeLen = 3600.0f * range(info(m_regime).minHours, info(m_regime).maxHours);
    }
}

Regime WeatherSystem::pickNext(float hour)
{
    // A seasonal Markov chain. Weather eases: clouds build before steady rain,
    // storms come out of fair or showery days, everything clears slowly.
    const int m = m_month;
    const bool summer = m >= 5 && m <= 9;
    const bool cold = m >= 10 || m <= 3;
    const float storms = summer ? 1.0f : (m == 4 || m == 10) ? 0.35f : 0.05f;
    const float fogSeason = (m >= 11 || m <= 4) ? 1.0f : 0.35f;
    const float lake = cold ? 1.0f : 0.0f;
    const float tropical = (m >= 8 && m <= 10) ? 1.0f : 0.0f;
    const float afternoon = (hour >= 11.0f && hour <= 19.0f) ? 1.5f : 0.7f;
    // Blizzards need a deep winter: a normal daily mean below about -1 C (Dec-Feb in Shy Town).
    const float deepWinter = smooth(0.0f, -3.0f, normalTemperature(m_day) + 0.5f * m_anomaly);
    float w[int(Regime::Count)] = {};
    switch (m_regime) {
    case Regime::Fair:
        w[int(Regime::Fair)] = 0.0f;
        w[int(Regime::Overcast)] = 3.0f;
        w[int(Regime::Showery)] = 2.5f;
        w[int(Regime::Thunderstorms)] = 3.0f * storms * afternoon;
        w[int(Regime::Squall)] = 0.25f * storms;
        w[int(Regime::Fog)] = 1.0f * fogSeason;
        w[int(Regime::Tropical)] = 0.3f * tropical;
        break;
    case Regime::Overcast:
        w[int(Regime::Fair)] = 3.0f;
        w[int(Regime::Rainy)] = 3.5f;
        w[int(Regime::Showery)] = 1.5f;
        w[int(Regime::Fog)] = 1.0f * fogSeason;
        w[int(Regime::LakeEffect)] = 2.0f * lake;
        w[int(Regime::Tropical)] = 0.4f * tropical;
        w[int(Regime::Blizzard)] = 0.6f * deepWinter;
        break;
    case Regime::Showery:
        w[int(Regime::Fair)] = 3.0f;
        w[int(Regime::Overcast)] = 2.0f;
        w[int(Regime::Thunderstorms)] = 2.0f * storms * afternoon;
        w[int(Regime::Rainy)] = 1.0f;
        break;
    case Regime::Rainy:
        w[int(Regime::Overcast)] = 3.0f;
        w[int(Regime::Showery)] = 2.0f;
        w[int(Regime::Fog)] = 1.0f * fogSeason;
        w[int(Regime::Fair)] = 0.5f;
        w[int(Regime::Blizzard)] = 0.8f * deepWinter; // the low deepens behind the snow
        break;
    case Regime::Thunderstorms:
        w[int(Regime::Fair)] = 3.0f;
        w[int(Regime::Showery)] = 2.0f;
        w[int(Regime::Overcast)] = 1.0f;
        w[int(Regime::Squall)] = 0.5f * storms;
        break;
    case Regime::Squall:
        w[int(Regime::Fair)] = 3.0f;
        w[int(Regime::Showery)] = 1.0f;
        w[int(Regime::Overcast)] = 1.0f;
        break;
    case Regime::Fog:
        w[int(Regime::Fair)] = 3.0f;
        w[int(Regime::Overcast)] = 2.0f;
        break;
    case Regime::LakeEffect:
        w[int(Regime::Overcast)] = 3.0f;
        w[int(Regime::Fair)] = 2.0f;
        break;
    case Regime::Tropical:
        w[int(Regime::Overcast)] = 2.0f;
        w[int(Regime::Showery)] = 2.0f;
        w[int(Regime::Rainy)] = 1.0f;
        break;
    case Regime::Blizzard:
        // Behind it: bitter, clear air, or lake-effect bands off the lake.
        w[int(Regime::Fair)] = 2.5f;
        w[int(Regime::Overcast)] = 1.5f;
        w[int(Regime::LakeEffect)] = 2.0f * lake;
        break;
    default:
        break;
    }
    float total = 0.0f;
    for (float v : w)
        total += v;
    if (total <= 0.0f)
        return Regime::Fair;
    float pick = unit() * total;
    for (int i = 0; i < int(Regime::Count); ++i) {
        pick -= w[i];
        if (pick < 0.0f && w[i] > 0.0f)
            return Regime(i);
    }
    return Regime::Fair;
}

void WeatherSystem::stepCells(float dt, float hour)
{
    (void)hour;
    const float dtw = dt * timeScale;
    const glm::vec2 steer = prevailingWind();
    for (Cell& c : m_cells) {
        c.age += dtw;
        // Cells move at real speed (game seconds), not on the weather clock:
        // a storm crosses the island in about half an hour, as a real one would.
        c.pos += c.vel * dt;
        if (c.kind != CellKind::Tropical && !c.line())
            c.vel = glm::mix(c.vel, steer * 1.6f + glm::vec2(1.0f, 0.0f), std::min(dt * 0.002f, 1.0f));
    }
    const float h = m_geo.halfSize + 12000.0f;
    m_cells.erase(std::remove_if(m_cells.begin(), m_cells.end(),
                                 [&](const Cell& c) {
                                     return c.age >= c.life || std::abs(c.pos.x) > h + c.length || std::abs(c.pos.y) > h + c.length;
                                 }),
                  m_cells.end());
}

void WeatherSystem::spawnCells(float dtw, float hour)
{
    const Regime r = m_blend > 0.5f ? m_next : m_regime;
    const glm::vec2 steer = prevailingWind();
    const float half = m_geo.halfSize;
    const float afternoon = smooth(10.0f, 14.0f, hour) * (1.0f - smooth(20.0f, 23.0f, hour));
    // New cells per weather hour.
    float rate = 0.0f;
    switch (r) {
    case Regime::Showery: rate = 3.0f; break;
    case Regime::Thunderstorms: rate = 1.2f + 3.0f * afternoon; break;
    case Regime::LakeEffect: rate = 0.6f; break;
    default: break;
    }
    int storms = 0, lines = 0;
    bool haveTropical = false;
    for (const Cell& c : m_cells) {
        storms += (c.kind == CellKind::Shower || c.kind == CellKind::Thunderstorm || c.kind == CellKind::Supercell || c.kind == CellKind::LakeBand) ? 1 : 0;
        lines += (c.kind == CellKind::Front || c.kind == CellKind::SquallLine) ? 1 : 0;
        haveTropical |= c.kind == CellKind::Tropical;
    }
    // The big systems: one each, brought in as their regime starts.
    if (m_spawnDebt >= 1.0f) {
        m_spawnDebt = 0.0f;
        Cell c;
        c.id = m_nextId++;
        if (r == Regime::Squall && lines == 0) {
            // A squall line coming in from the west, lying north-south, racing east.
            c.kind = CellKind::SquallLine;
            c.pos = {-half - 3000.0f, range(-2000.0f, 2000.0f)};
            c.axis = {0.0f, 1.0f};
            c.vel = {range(16.0f, 21.0f), range(-2.0f, 2.0f)};
            c.radius = 2600.0f;
            c.length = 2.0f * half + 12000.0f;
            c.peakRain = range(60.0f, 95.0f);
            c.severity = range(0.75f, 1.0f);
            c.life = (2.0f * half + 8000.0f) / c.vel.x * timeScale;
            m_cells.push_back(c);
        } else if (r == Regime::Rainy && lines == 0) {
            // A front: a band of steady rain from the west, slower.
            c.kind = CellKind::Front;
            c.pos = {-half - 4000.0f, range(-3000.0f, 3000.0f)};
            c.axis = glm::normalize(glm::vec2(0.25f, 1.0f));
            c.vel = {range(6.0f, 9.0f), range(-1.0f, 1.0f)};
            c.radius = 3200.0f;
            c.length = 2.0f * half + 16000.0f;
            c.peakRain = range(6.0f, 14.0f);
            c.severity = 0.2f;
            c.life = (2.0f * half + 8000.0f) / c.vel.x * timeScale;
            m_cells.push_back(c);
        } else if (r == Regime::Tropical && !haveTropical) {
            // Off the south coast, drifting north: the bands reach the south shore first.
            c.kind = CellKind::Tropical;
            c.pos = {range(-4000.0f, 4000.0f), half + 9000.0f};
            c.vel = {range(-0.5f, 0.5f), -range(2.0f, 3.5f)};
            c.radius = 14000.0f;
            c.peakRain = range(45.0f, 70.0f);
            c.severity = range(0.55f, 0.9f);
            c.life = range(8.0f, 14.0f) * 3600.0f;
            m_cells.push_back(c);
        }
    }
    if (rate <= 0.0f)
        return;
    // A new cell this step with probability rate x (weather hours passed).
    if (unit() > rate * dtw / 3600.0f || storms >= 14)
        return;
    Cell c;
    c.id = m_nextId++;
    // Where: storms start over the Ironbacks in the afternoon (the mountains
    // force the air up) and drift east; showers anywhere over land.
    glm::vec2 p{range(-half, half), range(-half, half)};
    if (r == Regime::LakeEffect) {
        // A band on the lake's downwind shore: try spots, keep the longest fetch over the lake.
        const glm::vec2 dir = glm::normalize(steer);
        float best = -1.0f;
        glm::vec2 at = p;
        for (int i = 0; i < 24; ++i) {
            const glm::vec2 q{range(-half, half), range(-half, half)};
            if (inLake(q) || shore(q) < 0.0f)
                continue;
            const float f = lakeFetch(q, dir) * smooth(4000.0f, 300.0f, std::abs(shore(q)));
            if (f > best)
                best = f, at = q;
        }
        if (best < 0.3f)
            return;
        c.kind = CellKind::LakeBand;
        c.axis = dir;
        c.pos = at - dir * 2500.0f; // the band starts over the water and runs inland
        c.vel = dir * 0.5f;
        c.radius = range(700.0f, 1200.0f);
        c.length = range(7000.0f, 11000.0f);
        c.peakRain = range(3.0f, 9.0f);
        c.severity = 0.25f;
        c.life = range(3.0f, 7.0f) * 3600.0f;
    } else {
        if (unit() < (r == Regime::Thunderstorms ? 0.5f : 0.35f))
            p.x = range(-half, -2500.0f);
        if (inLake(p) || shore(p) < -2000.0f)
            p.x -= 4000.0f; // storms build over land
        c.pos = p;
        c.vel = steer * 1.6f + glm::vec2(1.0f, 0.0f);
        if (r == Regime::Thunderstorms) {
            const bool super = unit() < 0.08f;
            c.kind = super ? CellKind::Supercell : CellKind::Thunderstorm;
            c.radius = super ? range(3500.0f, 5000.0f) : range(2000.0f, 3500.0f);
            c.peakRain = super ? range(80.0f, 120.0f) : range(30.0f, 80.0f);
            c.severity = super ? range(0.85f, 1.0f) : range(0.45f, 0.85f);
            c.life = super ? range(5400.0f, 9000.0f) : range(1800.0f, 3600.0f);
        } else {
            c.kind = CellKind::Shower;
            c.radius = range(900.0f, 2000.0f);
            c.peakRain = range(4.0f, 20.0f);
            c.severity = range(0.05f, 0.25f);
            c.life = range(600.0f, 1500.0f);
        }
    }
    m_cells.push_back(c);
}

void WeatherSystem::spawnStorm(glm::vec2 p, CellKind kind, float severity)
{
    Cell c;
    c.id = m_nextId++;
    c.kind = kind;
    c.pos = p;
    c.vel = prevailingWind() * 0.6f;
    c.severity = std::clamp(severity, 0.0f, 1.0f);
    switch (kind) {
    case CellKind::Supercell: c.radius = 4200.0f, c.peakRain = 100.0f, c.life = 7200.0f; break;
    case CellKind::Shower: c.radius = 1500.0f, c.peakRain = 12.0f, c.life = 1200.0f; break;
    default: c.kind = CellKind::Thunderstorm, c.radius = 3000.0f, c.peakRain = 70.0f, c.life = 3000.0f; break;
    }
    c.age = c.life * 0.3f; // already mature
    m_cells.push_back(c);
}

glm::vec2 WeatherSystem::spawnSupercellOver(glm::vec2 p, float severity, glm::vec2 motion)
{
    spawnStorm(p, CellKind::Supercell, severity);
    Cell& c = m_cells.back();
    if (glm::length(motion) > 0.5f)
        c.vel = motion;
    c.pos += p - c.updraft();
    return c.vel;
}

void WeatherSystem::setRegime(Regime r, bool instant)
{
    if (instant) {
        m_regime = m_next = r;
        m_blend = 0.0f;
        m_regimeAge = 0.0f;
        m_regimeLen = 3600.0f * range(info(r).minHours, info(r).maxHours);
        m_cells.erase(std::remove_if(m_cells.begin(), m_cells.end(), [](const Cell& c) { return c.kind == CellKind::Tropical || c.line(); }),
                      m_cells.end());
        if (r == Regime::Squall || r == Regime::Rainy || r == Regime::Tropical)
            m_spawnDebt = 1.0f;
        if (r == Regime::Fair || r == Regime::Fog || r == Regime::Overcast)
            m_cells.clear();
        spawnCells(0.0f, m_hour);
        if (r == Regime::Squall || r == Regime::Rainy) {
            // Instantly means the system is already here: put it over the middle of the island.
            for (Cell& c : m_cells)
                if (c.line()) {
                    c.age = c.life * 0.3f;
                    c.pos.x = -1500.0f;
                }
        }
        if (r == Regime::Tropical)
            for (Cell& c : m_cells)
                if (c.kind == CellKind::Tropical)
                    c.pos.y = m_geo.halfSize * 0.6f, c.age = c.life * 0.3f;
    } else {
        m_next = r;
        m_blend = 0.0f;
    }
}

void WeatherSystem::stepLightning(float dt)
{
    const float now = m_clock / std::max(timeScale, 0.01f); // game seconds
    m_flashes.erase(std::remove_if(m_flashes.begin(), m_flashes.end(), [&](const Flash& f) { return now - f.time > 120.0f; }),
                    m_flashes.end());
    for (Cell& c : m_cells) {
        float perMinute = 0.0f;
        switch (c.kind) {
        case CellKind::Thunderstorm: perMinute = 5.0f; break;
        case CellKind::Supercell: perMinute = 14.0f; break;
        case CellKind::SquallLine: perMinute = 25.0f; break; // the whole line
        case CellKind::Tropical: perMinute = 3.0f; break;
        default: break;
        }
        const float s = c.strength();
        c.flashBudget += perMinute * s * s * c.severity * dt / 60.0f;
        while (c.flashBudget >= 1.0f) {
            c.flashBudget -= 1.0f;
            Flash f;
            f.time = now;
            f.seed = rand();
            f.strength = range(0.5f, 1.5f);
            glm::vec2 at;
            if (c.line()) {
                at = c.pos + c.axis * range(-0.5f, 0.5f) * std::min(c.length, 2.0f * m_geo.halfSize) -
                     glm::normalize(c.vel) * range(0.0f, 0.6f) * c.radius;
            } else {
                const float a = range(0.0f, 2.0f * kPi), d = std::sqrt(unit()) * c.radius * (c.kind == CellKind::Tropical ? 0.3f : 0.6f);
                at = c.pos + glm::vec2(std::cos(a), std::sin(a)) * d;
            }
            f.ground = unit() < (c.kind == CellKind::Supercell ? 0.35f : 0.25f);
            if (f.ground) {
                const float y = m_geo.groundHeight ? m_geo.groundHeight(at) : 0.0f;
                f.pos = {at.x, y, at.y};
                if (m_geo.strikeTarget)
                    f.pos = m_geo.strikeTarget(f.pos);
            } else {
                f.pos = {at.x, range(1800.0f, 6000.0f), at.y};
            }
            m_flashes.push_back(f);
            m_newFlashes.push_back(f);
        }
    }
}

void WeatherSystem::forceGroundFlash(glm::vec3 p, float strength)
{
    Flash f;
    f.pos = glm::vec3(p.x, m_geo.groundHeight ? m_geo.groundHeight(glm::vec2(p.x, p.z)) : p.y, p.z);
    f.strength = std::clamp(strength, 0.5f, 1.5f);
    f.ground = true;
    f.seed = uint32_t(m_rng >> 17) ^ uint32_t(m_flashes.size() * 2654435761u) ^ 0x51u;
    m_forcedFlashes.push_back(f);
}

float roadFilmDepth(float rainRate)
{
    if (rainRate <= 0.0f)
        return 0.0f;
    // Gallaway (inches): WD = 0.00338 L^0.43 R^0.59 MTD^0.11 S^-0.42 - MTD,
    // L = 24 ft (two lanes), MTD = 0.04 in, S = 0.02.
    const float R = rainRate / 25.4f;
    const float wd = 0.00338f * 3.922f * std::pow(R, 0.59f) * 0.7018f * 5.173f - 0.04f;
    return std::max(wd * 25.4f, 0.0f);
}

float rainVisibility(float rainRate)
{
    if (rainRate <= 0.01f)
        return 1e9f;
    const float sigma = 0.16f * std::pow(rainRate, 0.74f); // per km
    return 3000.0f / sigma;
}

float evaporationRate(float tempC, float humid, float wind, float sunWm2, float cloudCover)
{
    // Penman (1948): open water dries by the sun's energy and by the wind
    // carrying moist air away, weighted by how fast saturation pressure climbs
    // with temperature. es kPa (Tetens), slope D kPa/C, psychrometric constant
    // 0.066 kPa/C, wind function 2.6 (1 + 0.54 u) mm/day/kPa.
    const float T = std::clamp(tempC, -30.0f, 45.0f);
    const float es = 0.6108f * std::exp(17.27f * T / (T + 237.3f));
    const float D = 4098.0f * es / ((T + 237.3f) * (T + 237.3f));
    const float gamma = 0.066f;
    const float deficit = std::max(es * (1.0f - std::clamp(humid, 0.0f, 1.0f)), 0.0f);
    const float Ea = 2.6f * (1.0f + 0.54f * std::max(wind, 0.0f)) * deficit;
    // Net radiation on a dark wet surface: ~90% of the sun absorbed, less the
    // longwave it sends to the sky (~100 W/m2 under clear night sky, little
    // under cloud). About 40% goes into the pavement itself, not into evaporation.
    const float Rn = 0.9f * std::max(sunWm2, 0.0f) - 100.0f * (1.0f - 0.8f * std::clamp(cloudCover, 0.0f, 1.0f));
    const float Erad = std::max(Rn, 0.0f) * 0.6f * 0.0864f / 2.45f;
    return std::max((D * Erad + gamma * Ea) / (D + gamma), 0.0f) / 24.0f;
}

float sunIrradiance(float sunUp, float cloudCover)
{
    // Clear sky by the sun's height, then Kasten & Czeplak (1980) for cloud.
    const float c = std::clamp(cloudCover, 0.0f, 1.0f);
    return 1000.0f * std::pow(std::clamp(sunUp, 0.0f, 1.0f), 1.2f) * (1.0f - 0.75f * std::pow(c, 3.4f));
}

void WeatherSystem::stepDrying(GroundWater& g, const WeatherHere& w, float sunUp, float dtw, float mm)
{
    const float wind = glm::length(glm::vec2(w.wind.x, w.wind.z));
    const bool raining = w.rainRate > 0.2f;
    // The air: near saturation in rain and fog, drier on sunny afternoons,
    // moister at night (the air cools toward its dew point) and over wet ground.
    float target = glm::mix(0.88f, 0.55f, std::clamp(sunUp * (1.0f - 0.7f * w.cloudCover), 0.0f, 1.0f)) + 0.12f * g.wet + 0.08f * w.cloudCover;
    if (raining)
        target = 0.97f;
    target = std::max(target, 0.9f + 0.1f * w.fog * float(w.fog > 0.1f));
    g.humid += (std::min(target, 1.0f) - g.humid) * std::min(1.0f, dtw / (raining ? 600.0f : 5400.0f));
    g.evap = raining ? 0.0f : evaporationRate(w.temperature, g.humid, wind, sunIrradiance(sunUp, w.cloudCover), w.cloudCover);
    const float off = g.evap / 3600.0f * dtw; // mm dried this step
    // The road's own texture holds ~0.4 mm before water runs off it; past that
    // most runs to the drains, and some gathers in the low spots (up to ~6 mm
    // across a puddle, which then only shrinks as it evaporates and seeps).
    constexpr float kHold = 0.4f, kPuddle = 6.0f;
    if (raining) {
        const float before = g.wet * kHold;
        const float held = std::min(kHold, before + mm);
        g.wet = std::min(1.0f, held / kHold);
        const float runoff = std::max(before + mm - kHold, 0.0f);
        if (w.rainRate > 1.0f)
            g.puddles = std::min(1.0f, g.puddles + runoff * 0.75f / kPuddle);
    } else {
        g.wet = std::max(0.0f, g.wet - off / kHold);
        g.puddles = std::max(0.0f, g.puddles - (off + 0.05f / 3600.0f * dtw) / kPuddle);
    }
    // Brick, concrete, wood and soil drink the rain (~2 mm wets their skin)
    // and give it back slowly once the surface film has gone: the water has to
    // come out from inside (falling-rate drying), so walls and pavements stay
    // dark for hours after the road shines dry.
    if (raining)
        g.porous = std::min(1.0f, g.porous + mm / 2.0f);
    else if (g.wet < 0.3f)
        g.porous = std::max(0.0f, g.porous - off * 0.5f / 1.5f);
    // Drops on glass and paint: a fraction of a millimetre, gone in minutes in
    // the sun, an hour in the shade. On clear, calm nights dew forms on them
    // (radiative cooling to the open sky), gone soon after sunrise.
    if (raining) {
        g.glass = std::min(1.0f, g.glass + mm / 0.2f);
    } else {
        g.glass = std::max(0.0f, g.glass - off / 0.12f);
        const float dewing = float(sunUp <= 0.0f) * smooth(0.75f, 0.95f, g.humid) * (1.0f - smooth(1.5f, 4.0f, wind)) *
                             (1.0f - smooth(0.3f, 0.8f, w.cloudCover)) * float(w.temperature > 0.5f);
        if (dewing > 0.0f)
            g.glass = std::max(g.glass, std::min(0.6f, g.glass + dewing * dtw / 7200.0f));
    }
}

void WeatherSystem::stepGround(float dtw, float hour)
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    const bool day = hour > 6.5f && hour < 19.5f;
    const float sunUp = day ? std::sin(std::clamp((hour - 6.5f) / 13.0f, 0.0f, 1.0f) * kPi) : 0.0f;
    // Autumn S11: the leaves coming off the trees. They follow the season's
    // curve, and a gale strips them early (a windy night at the peak can take a
    // fifth of what's left). In spring the new leaves come out on the curve.
    const float leafWind = glm::length(glm::vec2(at({0.0f, 0.0f, 0.0f}).wind.x, at({0.0f, 0.0f, 0.0f}).wind.z));
    const float canopy = canopyShareOn(m_day, m_anomaly);
    const float wasOn = m_leafOn;
    const bool autumn = m_day > 230.0f || m_day < 60.0f;
    if (autumn) {
        m_leafOn = std::min(m_leafOn, canopy);
        // Ready to fall (coloured) leaves go in the wind first: only once the drop has begun.
        const float ripe = smooth(0.99f, 0.8f, canopy) + (m_day > 300.0f ? 1.0f : 0.0f);
        m_leafOn -= m_leafOn * std::min(1.0f, ripe) * 0.03f * smooth(4.0f, 18.0f, leafWind) * dtw / 3600.0f;
        m_leafOn = std::max(m_leafOn, 0.0f);
    } else {
        m_leafOn = canopy;
    }
    const float dropped = std::max(0.0f, wasOn - m_leafOn);
    // 1 = about 4% of the canopy an hour: a windy day at the peak of the drop.
    m_leafFall = std::clamp(dropped / std::max(dtw / 3600.0f, 1e-4f) / 0.04f, 0.0f, 1.0f);
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            if (m_geo.groundHeight)
                p.y = m_geo.groundHeight({p.x, p.z});
            const WeatherHere w = at(p);
            g.air = w.temperature;
            const float mm = w.rainRate / 3600.0f * dtw; // mm fallen this step
            const float sun = sunUp * (1.0f - 0.8f * w.cloudCover);
            stepDrying(g, w, sunUp, dtw, mm);
            const float target = roadFilmDepth(w.rainRate);
            g.film += (target - g.film) * std::min(1.0f, dtw / (target > g.film ? 90.0f : 240.0f));
            // Frozen ground (spring S9) drains far slower: the water sits on it.
            const float drain = 1.0f - 0.6f * g.soilFrost;
            g.storage = std::max(0.0f, g.storage + mm - drain * (g.storage * dtw / (6.0f * 3600.0f) + 2.0f * dtw / 3600.0f));
            stepSnow(g, w, urbanAt({p.x, p.z}), dtw, sun);
            stepFrost(g, w, dtw, day ? sunUp : 0.0f);
            g.fallen += std::max(w.snowRate, 0.0f) / 3600.0f * dtw;
            stepLeaves(g, w.temperature, urbanAt({p.x, p.z}), dtw, dropped, glm::length(glm::vec2(w.wind.x, w.wind.z)), mm);
        }
}

// ---- Fallen leaves (autumn S11) --------------------------------------------------
//
// A street tree drops a few square metres of leaf for every square metre of
// crown (leaf area index ~3-5), so a fully treed block is covered several times
// over by mid November. In the woods they lie until the spring warmth and the
// worms take them (half gone by June); on Shy Town's streets the residents rake
// and blow them to the kerb, the crews bag and sweep them (the city's leaf
// collection runs late October to early December), so the cover in town stays
// a scatter that comes and goes. Fresh leaves are gold, orange and red; they
// brown in a week or two, faster when wet. Strong dry wind sweeps the open
// pavements and drifts them against kerbs and fences.

float WeatherSystem::canopyShareOn(float day, float anomaly)
{
    const float shift = std::clamp(anomaly, -6.0f, 6.0f) * 1.5f; // days later per K warmer
    const float out = smooth(108.0f - shift, 142.0f - shift, day);
    const float on = 1.0f - smooth(283.0f + shift, 320.0f + shift, day);
    return day < 200.0f ? out : on;
}

float WeatherSystem::leafCoverFor(float urban)
{
    // Woods and leafy suburbs most, the open farm country (hedgerows, woodlots)
    // less, downtown's few planters least.
    const float u = std::clamp(urban, 0.0f, 1.0f);
    return 0.75f + 0.2f * smooth(0.2f, 0.6f, u) - 0.82f * smooth(0.8f, 1.0f, u);
}

void WeatherSystem::stepLeaves(GroundWater& g, float T, float urban, float dtw, float dropped, float wind, float rainMM)
{
    const float days = dtw / 86400.0f;
    if (dropped > 0.0f) {
        // New leaves land on top: they're what you see even on a full carpet.
        const float fall = 3.5f * leafCoverFor(urban) * dropped;
        g.leafFresh += (1.0f - g.leafFresh) * std::min(1.0f, fall / std::max(g.leaves + fall, 0.25f));
        g.leaves = std::min(1.0f, g.leaves + fall);
    }
    if (g.leaves <= 0.0f) {
        g.leaves = g.leafFresh = 0.0f;
        return;
    }
    // Browning: ~10 days dry, ~5 wet; frost and snow kill the colour fast.
    const float brown = (1.0f / 10.0f + 0.1f * std::min(g.wet, 1.0f) + (T < -1.0f ? 0.15f : 0.0f) + (g.snowDepth > 0.02f ? 0.3f : 0.0f));
    g.leafFresh = std::max(0.0f, g.leafFresh - g.leafFresh * std::min(1.0f, brown * days));
    // Rot: slow in the cold, ~4 months to half in mild weather, under snow almost nothing.
    const float rot = smooth(2.0f, 18.0f, T) * (g.snowDepth > 0.05f ? 0.1f : 1.0f) / 120.0f;
    // People and crews: in town about a third raked, blown or bagged a week in the
    // collection season (late October to mid December: in the snow, the plows win).
    const float town = smooth(0.35f, 0.75f, urban);
    const float cleanup = town * (g.snowDepth > 0.05f ? 0.1f : 1.0f) / 18.0f;
    // A dry gale scours the open pavement (piled against kerbs: it stays there, just thinner).
    const float scour = (1.0f - std::min(g.wet, 1.0f)) * smooth(9.0f, 20.0f, wind) * town / 3.0f;
    (void)rainMM;
    g.leaves = std::max(0.0f, g.leaves - g.leaves * (rot + cleanup + scour) * days * 1.0f);
    if (g.leaves < 0.003f)
        g.leaves = g.leafFresh = 0.0f;
}

void WeatherSystem::settleLeaves(float leaves)
{
    // Run the season up to today a day at a time on a typical autumn: the drop on
    // its curve, the usual breeze, mild-to-cold days, browning and the cleanup.
    m_leafOn = canopyShareOn(m_day, m_anomaly);
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            const float urban = urbanAt({-h + (float(x) + 0.5f) * tile, -h + (float(z) + 0.5f) * tile});
            GroundWater s;
            float on = 1.0f;
            // Last year's drop starts in late August (day 240) before the
            // year turns: count back through the new year.
            float start = m_day >= 240.0f ? 240.0f : 240.0f - 365.0f;
            for (float d = start; d <= m_day - 1.0f; d += 1.0f) {
                const float dd = d < 0.0f ? d + 365.0f : d;
                const float now = (dd > 230.0f || dd < 60.0f) ? std::min(on, canopyShareOn(dd, 0.0f)) : on;
                const float drop = std::max(0.0f, on - now);
                on = now;
                s.wet = 0.35f;
                s.snowDepth = 0.5f * typicalSnowDepth(dd);
                stepLeaves(s, yearCurve(kMeanC, dd), urban, 86400.0f, drop, 4.0f, 0.0f);
                if (dd > 60.0f && dd < 230.0f)
                    on = 1.0f;
            }
            g.leaves = leaves >= 0.0f ? std::clamp(leaves, 0.0f, 1.0f) : s.leaves;
            g.leafFresh = leaves >= 0.0f ? (s.leafFresh > 0.0f ? s.leafFresh : 0.8f) : s.leafFresh;
        }
}

// ---- Hoar frost and frozen puddles (winter S7) ---------------------------------
//
// On a clear, calm night grass and roofs radiate their heat to the sky and
// cool several degrees below the air (up to ~5 C under a clear sky with no
// wind; cloud and wind mix the warmth back down). When they fall below both
// freezing and the dew point, the air's vapour deposits straight onto them as
// ice crystals: hoar frost, building over a few hours toward dawn. The
// morning sun takes it off in an hour or two (longer in shade, never on a
// grey sub-zero day until it warms); rain washes it off, snow buries it.
// Puddles freeze over in a few hours below -1 C and thaw above +1 C.
void WeatherSystem::stepFrost(GroundWater& g, const WeatherHere& w, float dtw, float sunUp)
{
    const float T = w.temperature;
    const float clear = 1.0f - std::clamp(w.cloudCover, 0.0f, 1.0f);
    // On a clear night the ground chills the air above it into a shallow,
    // stable layer that the wind aloft slides over: down at the grass the
    // breeze falls to about half of the 10 m wind (the evening lull).
    const float wind = glm::length(glm::vec2(w.wind.x, w.wind.z)) * (sunUp > 0.05f ? 1.0f : 1.0f - 0.5f * clear);
    const float radiate = (sunUp > 0.05f ? 0.0f : 5.0f) * std::pow(clear, 1.5f) * (1.0f - smooth(1.5f, 6.0f, wind));
    const float surface = T - radiate;
    // Near the ground the night air cools with the grass under it, so its
    // relative humidity climbs toward dawn on clear, still nights (typically
    // 85-95 % at sunrise in a Midwest winter) even when the afternoon was dry.
    float rh = outsideHumidity(w);
    if (sunUp <= 0.05f)
        rh = std::max(rh, 0.8f + 0.12f * clear * (1.0f - smooth(1.5f, 6.0f, wind)));
    const float dewPoint = T - (1.0f - rh) * 100.0f / 5.0f; // Lawrence's rule of thumb
    const float hours = dtw / 3600.0f;
    if (w.rainRate > 0.1f || g.snowDepth > 0.02f) {
        g.frost = std::max(0.0f, g.frost - hours * 3.0f);
    } else if (surface < 0.0f && surface < dewPoint + 0.5f) {
        g.frost = std::min(1.0f, g.frost + hours / 3.0f * smooth(0.0f, 2.5f, dewPoint + 0.5f - surface));
    } else {
        g.frost = std::max(0.0f, g.frost - hours * (sunUp * (1.0f - 0.7f * w.cloudCover) * 1.2f + (T > 1.0f ? 1.5f : 0.05f)));
    }
    if (T < -1.0f)
        g.puddleIce = std::min(1.0f, g.puddleIce + hours / 3.0f * std::clamp(-T / 3.0f, 0.3f, 2.5f));
    else if (T > 1.0f)
        g.puddleIce = std::max(0.0f, g.puddleIce - hours / 1.5f * std::clamp(T / 2.0f, 0.5f, 3.0f) - hours * sunUp);
}

// ---- Snow on the ground and the roads (winter S1) -----------------------------
//
// Per tile, on the weather clock:
//   - Open ground and roofs: snow falls at a density set by the temperature
//     (Hedstrom & Pomeroy: 50 + 1.7 (T + 15)^1.5 kg/m3, ~12:1 on an average
//     day, 5:1 wet, 20-30:1 in the cold), settles toward 250-450 kg/m3 over
//     days, melts by degree-days (3.5 mm per C per day, more in sun and rain,
//     faster on city pavement) and goes grey and crusted as it ages.
//   - Roads: traffic packs the snow; plows push it to the kerbs past ~2 inches
//     (Shy Town's crews: the city's arterials first; country roads less
//     often); salt (spread as soon as it snows in the city) turns snow to
//     slush down to about 15 F (-9.4 C); slush drains away or, when it gets
//     cold again without enough salt, freezes into black ice. S4 replaces the
//     abstract crews here with real trucks.
void WeatherSystem::stepSnow(GroundWater& g, const WeatherHere& w, float urban, float dtw, float sun)
{
    const float T = w.temperature;
    const float hours = dtw / 3600.0f;
    const float snowMM = w.snowRate * hours;
    const float rainMM = w.rainRate * hours;
    float meltOut = 0.0f; // mm of meltwater off the snowpack this step
    // ---- Open ground ----
    if (snowMM > 0.0f) {
        const float rho = std::clamp(50.0f + 1.7f * std::pow(std::max(T + 15.0f, 0.0f), 1.5f), 50.0f, 250.0f);
        g.snowDepth += snowMM / rho;
        g.snowWater += snowMM;
        g.fresh = std::min(1.0f, g.fresh + snowMM / 0.8f); // a millimetre of water (a centimetre of snow) whitens it again
    }
    if (g.snowWater > 0.0f) {
        float rho = g.snowWater / std::max(g.snowDepth, 1e-4f);
        // Settling: toward 250 kg/m3 in the cold, 450 when it is thawing, over a couple of days.
        const float target = T > -1.0f ? 450.0f : 250.0f;
        const float tau = (T > -1.0f ? 0.6f : 2.5f) * 86400.0f;
        if (rho < target)
            rho += (target - rho) * std::min(dtw / tau, 1.0f);
        // Melt.
        float melt = 0.0f;
        if (T > 0.0f)
            melt += 3.5f * T * dtw / 86400.0f * (1.0f + 0.6f * urban);
        melt += 4.0f * sun * dtw / 86400.0f * smooth(-4.0f, 1.0f, T) * (1.0f - 0.5f * g.fresh); // old snow soaks up the sun
        melt += rainMM * std::max(T, 0.0f) / 80.0f + rainMM * 0.15f; // rain on snow
        melt = std::min(melt, g.snowWater);
        g.snowWater -= melt;
        if (g.snowWater < 0.02f && snowMM <= 0.0f) { // the last traces gone (not the first flakes of a new fall)
            g.snowWater = g.snowDepth = 0.0f;
        } else {
            g.snowDepth = g.snowWater / rho;
        }
        if (melt > 0.0f) { // melt water runs off: wet ground, puddles in the city
            g.wet = std::min(1.0f, g.wet + melt / 0.5f);
            // Spring S9: the melt pools in every low spot and blocked drain
            // (grey slush lakes at the corners) and fills the ground and the
            // sewers like rain: most of it runs off frozen ground (it can't soak
            // in), about half soaks away where the soil has thawed.
            g.puddles = std::min(1.0f, g.puddles + melt / (6.0f - 2.0f * urban));
            g.storage += melt * (0.45f + 0.5f * g.soilFrost);
            meltOut += melt;
        }
        // Ageing: grey and crusted in about a day and a half, faster in the city's grime.
        g.fresh = std::max(0.0f, g.fresh - dtw / (86400.0f * (1.5f - 0.9f * urban)) - (T > 0.0f ? dtw / 43200.0f : 0.0f));
    } else {
        g.fresh = 0.0f;
    }
    // ---- Roads ----
    const bool city = urban > 0.25f;
    g.roadSnow += snowMM;
    // Salt: the city's spreaders go out as soon as it snows (and onto ice);
    // country roads see a little on the highways. It washes off over a day.
    const float saltTarget = city ? 1.0f : 0.35f;
    if ((snowMM > 0.0f && w.snowRate > 0.15f) || g.ice > 0.2f || (g.slush > 0.5f && T < 0.0f))
        g.salt = std::min(saltTarget, g.salt + dtw / ((city ? 1.5f : 4.0f) * 3600.0f));
    g.salt = std::max(0.0f, g.salt - dtw / (30.0f * 3600.0f) - rainMM * 0.03f);
    // Plows: past ~2 inches (5 mm of water) in the city, ~4 inches out in the country.
    {
        const float trigger = city ? 5.0f : 10.0f;
        const float every = (city ? 1.5f : 4.0f) * 3600.0f;
        if (g.roadSnow > trigger) {
            const float moved = (g.roadSnow - 1.0f) * std::min(dtw / every, 1.0f);
            g.roadSnow -= moved;
            g.berm += moved;
        }
    }
    // Salt and warmth turn the snow on the road to slush.
    {
        float toSlush = 0.0f;
        if (T > -9.4f)
            toSlush += g.salt * (1.5f + 0.35f * (T + 9.4f)) * hours; // mm per hour
        if (T > 0.0f)
            toSlush += (3.5f * T * dtw / 86400.0f + 6.0f * sun * dtw / 86400.0f) * 2.0f; // dark asphalt in the sun
        toSlush += 0.4f * urban * hours * smooth(-8.0f, -2.0f, T);                  // tyres churn it
        toSlush = std::min(toSlush, g.roadSnow);
        g.roadSnow -= toSlush;
        g.slush += toSlush;
    }
    // Slush drains, splashes off and dries (hours); it keeps the road wet.
    if (g.slush > 0.0f) {
        const float gone = g.slush * std::min(dtw / ((T > 0.0f ? 2.0f : 5.0f) * 3600.0f), 1.0f) + 0.1f * hours * urban;
        g.slush = std::max(0.0f, g.slush - gone);
        g.wet = std::max(g.wet, smooth(0.0f, 0.6f, g.slush));
    }
    // Black ice: slush or a wet road freezing with too little salt to stop it.
    {
        const float brine = g.salt * smooth(-12.0f, -6.0f, T); // salt stops working below ~15 F
        if (T < -0.5f && brine < 0.6f) {
            const float water = g.slush + g.wet * 0.3f;
            const float freeze = std::min(1.0f, hours * (0.5f + 0.15f * (-T))) * (1.0f - brine);
            g.ice = std::min(1.0f, g.ice + smooth(0.0f, 0.8f, water) * freeze);
            g.slush = std::max(0.0f, g.slush - g.slush * freeze);
        }
        if (T > 0.5f || brine > 0.6f)
            g.ice = std::max(0.0f, g.ice - hours * (0.6f + 0.3f * std::max(T, 0.0f) + brine));
    }
    // Plowed ridges along the kerbs melt like the open ground (slowly: dense, dirty).
    if (g.berm > 0.0f) {
        float m = T > 0.0f ? 2.0f * T * dtw / 86400.0f : 0.0f;
        m += 2.0f * sun * dtw / 86400.0f * smooth(-4.0f, 1.0f, T);
        g.berm = std::max(0.0f, g.berm - m);
    }
    if (g.roadSnow < 0.01f && snowMM <= 0.0f)
        g.roadSnow = 0.0f;
    stepSoil(g, T, urban, dtw, sun, meltOut + (T > 0.0f ? rainMM : 0.0f));
}

// ---- Frost in the soil and mud season (spring S9) --------------------------------
//
// Frost goes down on cold, snow-free nights (a few centimetres of snow
// insulates like ten of soil; a foot of it keeps the ground almost unfrozen)
// at roughly Stefan's rate: Shy Town's lawns freeze ~0.3-0.6 m down by
// February, more under ploughed, bare ground. It thaws from the top in
// March: the top 10-20 cm goes soft while the frozen layer below holds the
// water up (no drainage), so every bit of melt and rain stays at the surface.
// That's mud season: verges, ballfields, farm tracks and lawns go to
// sucking mud for a few weeks, then dry in days once the frost is out.
void WeatherSystem::stepSoil(GroundWater& g, float T, float urban, float dtw, float sun, float waterMM)
{
    const float days = dtw / 86400.0f;
    const float insulation = 1.0f / (1.0f + std::pow(g.snowDepth / 0.04f, 1.5f)); // 4 cm of snow halves it, a foot all but stops it
    const float city = 1.0f + 0.8f * urban; // pipes, basements, dark paving: the city's ground runs warmer
    if (T < 0.0f) {
        if (g.soilThaw > 0.0f) {
            // A cold night refreezes the thin thawed top first (shallow: fast).
            g.soilThaw = std::max(0.0f, g.soilThaw - 0.003f * (-T) * insulation / (0.02f + g.soilThaw) * days);
        } else {
            // Frost goes down ~ sqrt(freezing degree-days) (Stefan: ~0.6 m after
            // 240 degree-days on bare ground; the frozen layer insulates itself).
            const float rate = 0.003f * (-T) * insulation / (0.05f + g.soilFrost) / city;
            g.soilFrost = std::min(1.0f, g.soilFrost + rate * days);
        }
        // Mud stiffens and freezes into hard ruts.
        g.mud = std::max(0.0f, g.mud - days * smooth(0.0f, -4.0f, T) * 0.8f);
    } else if (g.soilFrost > 0.0f) {
        // Thaw from the top: the air's warmth and the sun on bare ground (slow
        // under snow, which first has to go), ~sqrt(thawing degree-days): two to
        // four weeks of March take a hard winter's frost out.
        const float rate = (0.001f * T + 0.0025f * sun) * insulation * city / (0.05f + g.soilThaw);
        g.soilThaw += rate * days;
        if (g.soilThaw >= g.soilFrost)
            g.soilFrost = g.soilThaw = 0.0f; // thawed right through: it drains at last
    }
    // The water that stays at the surface: all of it over the frozen layer
    // once the top has thawed, little of it on thawed, draining ground.
    const bool perchedLayer = g.soilFrost > 0.02f && g.soilThaw > 0.01f;
    const float perched = perchedLayer ? smooth(-1.0f, 1.5f, T) : 0.1f;
    if (waterMM > 0.0f && T > -0.5f)
        g.mud = std::min(1.0f, g.mud + waterMM * perched / 10.0f);
    // Drying: soaks away within a day or two once the frost is out (much
    // slower over it), faster in sun, wind and warmth.
    if (T > 0.0f) {
        const float tau = (perchedLayer ? 9.0f : 1.6f) / ((0.6f + 0.8f * sun) * (1.0f + 0.05f * T));
        g.mud = std::max(0.0f, g.mud - g.mud * std::min(days / tau, 1.0f));
    }
}

SnowHere WeatherSystem::snowAt(glm::vec3 p) const
{
    const GroundWater& g = groundAt(p);
    SnowHere s;
    s.depth = g.snowDepth;
    // A dusting (under a centimetre) leaves grass and dark ground showing;
    // about 8 cm buries it all.
    s.cover = smooth(0.0f, 0.08f, g.snowDepth);
    s.fresh = g.fresh;
    s.roadCover = smooth(0.0f, 2.5f, g.roadSnow);
    s.slush = smooth(0.0f, 1.5f, g.slush);
    s.ice = std::clamp(g.ice, 0.0f, 1.0f);
    // The ridges: a block's kerbs take the snow off ~7 m of road each side,
    // packed to ~500 kg/m3, heaped about twice as high as it is wide.
    s.berm = std::min(g.berm / 500.0f * 7.0f, 1.4f);
    s.temperature = at(p).temperature;
    return s;
}

void WeatherSystem::settleSnow(float depth)
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            if (m_geo.groundHeight)
                p.y = m_geo.groundHeight({p.x, p.z});
            const WeatherHere w = at(p);
            g.air = w.temperature;
            if (depth <= 0.0f || (w.temperature > 3.0f && p.y < snowLine())) {
                g.snowWater = g.snowDepth = g.fresh = g.roadSnow = g.slush = g.ice = g.salt = g.berm = 0.0f;
                continue;
            }
            // More up the mountains (colder, more of it falls as snow and stays).
            const float d = depth * (1.0f + 0.004f * std::max(p.y - 150.0f, 0.0f));
            const float rho = 140.0f;
            g.snowDepth = d;
            g.snowWater = d * rho;
            g.fresh = w.snowRate > 0.05f ? 1.0f : 0.6f;
            const float urban = urbanAt({p.x, p.z});
            const bool city = urban > 0.25f;
            // The crews have been round: city streets plowed and salted to slush,
            // country roads plowed once and packed.
            const float onRoad = std::min(g.snowWater, city ? 1.0f : 4.0f);
            g.roadSnow = city ? onRoad * (w.snowRate > 0.05f ? 1.0f : 0.3f) : onRoad;
            g.slush = city && w.temperature > -9.4f ? 1.2f : 0.0f;
            g.salt = city ? 0.9f : 0.3f;
            g.berm = g.snowWater * (city ? 0.9f : 0.6f);
            g.ice = 0.0f;
            g.wet = std::max(g.wet, city ? 0.6f : 0.2f);
        }
}

void WeatherSystem::settleFrost(float hour, float puddles, float frost)
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    const float dtw = 1200.0f; // 20-minute steps over the last ten hours
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            if (m_geo.groundHeight)
                p.y = m_geo.groundHeight({p.x, p.z});
            WeatherHere w = at(p);
            if (puddles >= 0.0f)
                g.puddles = std::max(g.puddles, puddles);
            g.frost = 0.0f;
            g.puddleIce = 0.0f;
            const float now = w.temperature;
            for (int k = 30; k > 0; --k) {
                float hr = std::fmod(hour - float(k) * dtw / 3600.0f + 48.0f, 24.0f);
                const bool day = hr > 6.5f && hr < 19.5f;
                const float sunUp = day ? std::sin(std::clamp((hr - 6.5f) / 13.0f, 0.0f, 1.0f) * kPi) : 0.0f;
                // The air through the night: the day's swing (~8 C in a Midwest
                // winter, less under cloud) around where it stands now.
                const float swing = 4.0f * (1.0f - 0.6f * std::clamp(w.cloudCover, 0.0f, 1.0f));
                const auto shape = [](float t) { return -std::cos((t - 3.0f) / 24.0f * 2.0f * kPi); }; // low ~3-6 AM, high ~3 PM
                w.temperature = now + swing * (shape(hr) - shape(std::fmod(hour + 24.0f, 24.0f)));
                stepFrost(g, w, dtw, sunUp);
            }
            if (frost >= 0.0f && g.snowDepth <= 0.02f)
                g.frost = std::clamp(frost, 0.0f, 1.0f);
        }
}

void WeatherSystem::settleSoil(float mud)
{
    // A typical run of days up to today (each a cold night and a milder day
    // about the normal, the anomaly fading in over the last week, the usual
    // snow cover insulating it, the melt of that snow and ~2 mm a day of
    // spring rain) puts the frost into each tile's soil and the mud on top.
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    // Each tile against the air mass alone (the lake, height, the city's heat).
    const float base = airMassTemperature(0.4f);
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            const glm::vec2 p{-h + (float(x) + 0.5f) * tile, -h + (float(z) + 0.5f) * tile};
            const float urban = urbanAt(p);
            const float offset = dryTemperature({p.x, m_geo.groundHeight ? m_geo.groundHeight(p) : 0.0f, p.y}, 0.4f) - base;
            const float snowNow = g.snowDepth;
            GroundWater s = g;
            s.soilFrost = s.soilThaw = s.mud = 0.0f;
            for (int k = 150; k > 0; --k) {
                const float d = m_day - float(k);
                const float a = m_anomaly * std::exp(-float(k) / 4.0f);
                const float t = yearCurve(kMeanC, d) + a + offset;
                const float swing = yearCurve(kSwingC, d);
                // Shy Town's snow comes and goes: on the whole the cover insulates like about half the average depth.
                const float snowDepth = k > 2 ? 0.5f * typicalSnowDepth(d) * (offset < -3.0f ? 2.0f : 1.0f) : snowNow;
                const float meltMM = std::max(0.0f, typicalSnowDepth(d - 1.0f) - typicalSnowDepth(d)) * 250.0f;
                s.snowDepth = snowDepth;
                stepSoil(s, t - swing, urban, 43200.0f, 0.0f, 0.0f);
                stepSoil(s, t + swing, urban, 43200.0f, 0.5f, meltMM + (t + swing > 0.0f ? 2.0f : 0.0f));
            }
            g.soilFrost = s.soilFrost;
            g.soilThaw = s.soilThaw;
            g.mud = mud >= 0.0f ? std::clamp(mud, 0.0f, 1.0f) : s.mud;
            // The water standing in mud season is in the ground's store too
            // (the freshet that lifts the river ice).
            g.storage = std::max(g.storage, 25.0f * g.mud);
        }
}

void WeatherSystem::setRoadSnow(float mm)
{
    for (GroundWater& g : m_ground) {
        if (g.snowWater <= 0.0f)
            continue;
        g.roadSnow = std::max(mm, 0.0f);
        g.slush = 0.0f;
        g.salt = 0.0f;
        g.ice = 0.0f;
        g.fallen = std::max(g.fallen, g.snowWater);
    }
}

void WeatherSystem::settleGround()
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            const glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            const WeatherHere w = at(p);
            g.air = w.temperature;
            const float r = w.rainRate;
            g.wet = std::max(g.wet, smooth(0.1f, 1.0f, r));
            g.puddles = std::max(g.puddles, smooth(1.0f, 20.0f, r));
            g.film = roadFilmDepth(r);
            g.storage = std::max(g.storage, std::min(r * 0.5f, 40.0f));
            if (r > 0.2f) {
                g.porous = std::max(g.porous, smooth(0.2f, 4.0f, r));
                g.glass = std::max(g.glass, smooth(0.1f, 1.5f, r));
                g.humid = 0.97f;
            }
        }
}

void WeatherSystem::dryAfterRain(float hours, float hourNow)
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    constexpr float kStep = 60.0f;
    const int steps = int(std::max(hours, 0.0f) * 3600.0f / kStep);
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            WeatherHere w = at(p);
            w.rainRate = 0.0f;
            g.wet = g.puddles = g.porous = g.glass = 1.0f;
            g.humid = 0.97f;
            g.film = 0.0f;
            for (int i = 0; i < steps; ++i) {
                const float hr = hourNow - hours + (float(i) + 0.5f) * kStep / 3600.0f;
                const float hd = hr - 24.0f * std::floor(hr / 24.0f);
                const float sunUp = hd > 6.5f && hd < 19.5f ? std::sin(std::clamp((hd - 6.5f) / 13.0f, 0.0f, 1.0f) * kPi) : 0.0f;
                stepDrying(g, w, sunUp, kStep, 0.0f);
            }
        }
}

const GroundWater& WeatherSystem::groundAt(glm::vec3 p) const { return m_ground[tileOf({p.x, p.z})]; }

float WeatherSystem::groundWaterAt(glm::vec3 p) const { return smooth(15.0f, 50.0f, groundAt(p).storage); }

// ---- What the weather is at a place ------------------------------------------

void WeatherSystem::cellAt(const Cell& c, glm::vec2 p, WeatherHere& w, float& rainCore, float cold, float lakeBoost) const
{
    const float s = c.strength();
    if (s <= 0.0f)
        return;
    const glm::vec2 d = p - c.pos;
    const glm::vec2 move = glm::length(c.vel) > 0.01f ? glm::normalize(c.vel) : glm::vec2(1.0f, 0.0f);
    float cover = 0.0f, rain = 0.0f, sev = 0.0f, gust = 0.0f, tower = 0.0f, flat = 0.0f, hail = 0.0f;
    glm::vec2 outflow{0.0f};
    // Rain falls in streaks and blobs, not a smooth disc: a pattern carried with the cell.
    const float lumpy = 0.65f + 0.7f * noise2((p - c.pos) / 900.0f + glm::vec2(float(c.id % 97), 3.0f), c.id);
    if (c.kind == CellKind::Tropical) {
        const float r = glm::length(d);
        const float R = c.radius;
        const float rmax = 0.1f * R;
        const float theta = std::atan2(-d.y, d.x); // map angle (north up)
        const float arm = 0.5f + 0.5f * std::cos(2.0f * theta + 5.0f * std::log(std::max(r, 1.0f) / rmax));
        const float eyewall = std::exp(-((r - rmax) / (0.05f * R)) * ((r - rmax) / (0.05f * R)));
        const float bands = std::pow(arm, 3.0f) * smooth(R, 0.25f * R, r) * smooth(0.5f * rmax, 1.5f * rmax, r);
        rain = c.peakRain * s * std::max(eyewall, 0.6f * bands) * lumpy;
        cover = s * smooth(1.3f * R, 0.5f * R, r) * smooth(0.3f * rmax, 0.8f * rmax, r); // a clear eye
        flat = 0.5f * cover;
        tower = std::max(eyewall, bands) * s;
        sev = c.severity * s * std::max(eyewall, 0.7f * bands) + 0.4f * c.severity * s * smooth(R, 0.3f * R, r);
        // Winds turning anticlockwise on a north-up map, drawn in toward the eye.
        const float vmax = 18.0f + 22.0f * c.severity;
        const float v = s * vmax * (r < rmax ? r / rmax : std::pow(rmax / r, 0.6f)) * smooth(1.6f * R, R, r) * 1.0f;
        if (r > 1.0f) {
            const glm::vec2 tangent = glm::vec2(d.y, -d.x) / r;
            outflow += (tangent - 0.3f * d / r) * v;
        }
        gust = smooth(0.25f, 0.9f, eyewall) * s;
    } else if (c.line()) {
        const glm::vec2 across = move;
        const float a = glm::dot(d, across);                  // + ahead of the line
        const float along = glm::dot(d, c.axis);
        const float ends = smooth(0.5f * c.length, 0.5f * c.length - 3000.0f, std::abs(along));
        const float r = c.radius;
        if (c.kind == CellKind::SquallLine) {
            // Heavy rain just behind the leading edge, lighter "trailing" rain far behind,
            // the gust front and shelf cloud running ahead.
            const float core = std::exp(-((a + 0.35f * r) / (0.35f * r)) * ((a + 0.35f * r) / (0.35f * r)));
            const float trail = smooth(-4.0f * r, -1.5f * r, a) * smooth(0.0f, -0.8f * r, a);
            rain = c.peakRain * (core * lumpy + 0.08f * trail);
            cover = smooth(-5.0f * r, -3.5f * r, a) * smooth(0.8f * r, 0.1f * r, a);
            flat = 0.6f * trail;
            tower = core;
            sev = c.severity * std::max(core, 0.5f * smooth(0.6f * r, 0.0f, a) * smooth(-0.8f * r, 0.0f, a));
            gust = std::exp(-((a - 0.2f * r) / (0.3f * r)) * ((a - 0.2f * r) / (0.3f * r)));
            outflow += move * (gust * c.severity * 26.0f);
        } else if (c.kind == CellKind::Front) {
            const float band = std::exp(-(a / r) * (a / r));
            rain = c.peakRain * band * lumpy;
            cover = smooth(-6.0f * r, -3.0f * r, a) * smooth(2.5f * r, 0.5f * r, a);
            flat = cover;
            sev = c.severity * band;
            outflow += move * (3.0f * band);
        } else { // lake band: along runs downwind from over the lake to inland
            const float acrossBand = glm::dot(d, perp(c.axis));
            const float startEnd = smooth(-0.5f * c.length, -0.5f * c.length + 1500.0f, along) * smooth(0.5f * c.length, 0.5f * c.length - 2500.0f, along);
            const float band = std::exp(-(acrossBand / r) * (acrossBand / r)) * startEnd;
            rain = c.peakRain * band * lumpy;
            cover = smooth(2.2f * r, 0.6f * r, std::abs(acrossBand)) * startEnd;
            flat = 0.4f * cover;
            tower = 0.4f * band;
            sev = c.severity * band;
        }
        rain *= s * ends;
        cover *= s * ends;
        flat *= s * ends;
        tower *= s * ends;
        sev *= s * ends;
        gust *= s * ends;
        outflow *= s * ends;
    } else {
        const float r = c.radius;
        const float dist = glm::length(d);
        // Cumulus stage: towers, hardly any rain; mature: the core rains hard.
        const float rainStage = smooth(0.2f, 0.6f, s);
        cover = s * smooth(1.7f * r, 0.8f * r, dist);
        tower = (c.kind == CellKind::Shower ? 0.4f : 1.0f) * s * smooth(1.3f * r, 0.4f * r, dist);
        rain = c.peakRain * rainStage * s * std::exp(-(dist / (0.55f * r)) * (dist / (0.55f * r))) * lumpy;
        if (c.kind == CellKind::Supercell) {
            // A classic supercell isn't a disc of rain. The core (rain and hail) falls ahead and
            // left of its motion; the updraft on the rear flank is rain-free (the dark flat base
            // with the wall cloud), and the rear-flank downdraft wraps a thin curtain of rain round
            // it: the hook. That's where tornadoes come down, and why chasers can see them from
            // the south and west while the north and east get the rain and hail.
            const glm::vec2 right(-move.y, move.x);
            const glm::vec2 core = c.pos + (0.25f * move - 0.15f * right) * r;
            const float cd = glm::length(p - core);
            const glm::vec2 du = p - c.updraft();
            const float ud = glm::length(du);
            const float base = std::exp(-(ud / (0.13f * r)) * (ud / (0.13f * r)));
            const float ringR = 0.17f * r, ringW = 0.045f * r;
            const float wrap = ud > 1.0f ? smooth(-0.6f, 0.5f, glm::dot(du / ud, right - move)) : 0.0f;
            const float hook = std::exp(-((ud - ringR) / ringW) * ((ud - ringR) / ringW)) * wrap;
            const float main = std::exp(-(cd / (0.45f * r)) * (cd / (0.45f * r)));
            rain = c.peakRain * rainStage * s * (std::max(main * (1.0f - 0.97f * base), 0.25f * hook)) * lumpy;
            // Hail falls in the heart of the core, right by the updraft that grew it: quarter to
            // golf-ball size in most supercells, baseballs (70 mm) in the most severe.
            const float sevN = std::clamp((c.severity - 0.6f) / 0.4f, 0.0f, 1.0f);
            hail = (19.0f + 51.0f * sevN) * smooth(0.45f, 0.85f, main) * (1.0f - base) * rainStage * s;
            // The wall cloud: under the updraft the base hangs lower (rain-cooled air
            // drawn in from the core condenses sooner), a few hundred metres below the
            // rest of the rain-free base. The clouds take their base from here.
            const float wall = base * s * smooth(0.5f, 0.9f, c.severity);
            w.cloudBase = std::min(w.cloudBase, glm::mix(w.cloudBase, std::max(0.55f * w.cloudBase, 250.0f), wall));
        } else if (c.kind == CellKind::Thunderstorm && c.severity > 0.7f) {
            // A strong ordinary storm: pea to marble hail in its core.
            hail = (6.0f + 45.0f * (c.severity - 0.7f)) * smooth(0.6f, 0.9f, std::exp(-(dist / (0.3f * r)) * (dist / (0.3f * r)))) * rainStage * s;
        }
        sev = c.severity * s * smooth(1.6f * r, 0.5f * r, dist);
        // The anvil: high flat cloud spreading downwind (and the light rain under it as the storm dies).
        if (c.kind != CellKind::Shower) {
            const glm::vec2 anvil = c.pos + move * (1.6f * r);
            const float ad = glm::length(p - anvil);
            const float anv = s * smooth(2.4f * r, 1.0f * r, ad);
            cover = std::max(cover, 0.85f * anv);
            flat = std::max(flat, 0.5f * anv);
        }
        // The gust front: rain-cooled air pouring out of the storm, running ahead of it.
        if (c.kind != CellKind::Shower && dist > 1.0f) {
            const float ring = r * (0.8f + 0.5f * s);
            const float band = std::exp(-((dist - ring) / (0.3f * r)) * ((dist - ring) / (0.3f * r)));
            const float ahead = smooth(-0.3f, 0.6f, glm::dot(d / dist, move));
            gust = band * ahead * rainStage * s;
            const float speed = (c.kind == CellKind::Supercell ? 32.0f : 22.0f) * c.severity;
            outflow += (d / dist) * gust * speed;
            // Under the core: a strong, gusty downdraft spreading out.
            outflow += (d / dist) * (rainStage * s * smooth(0.9f * r, 0.2f * r, dist) * 0.35f * speed);
        }
    }
    // Cold air holds little water: fronts and showers drop far less in winter
    // (as snow). Lake bands are the exception: the colder the air over the
    // open lake, the harder they snow.
    rain *= c.kind == CellKind::LakeBand ? lakeBoost : cold;
    w.cloudCover = 1.0f - (1.0f - w.cloudCover) * (1.0f - std::clamp(cover, 0.0f, 1.0f));
    w.stratus = std::max(w.stratus, flat);
    w.towering = std::max(w.towering, tower);
    w.rainRate += rain;
    w.hail = std::max(w.hail, cold < 0.05f ? 0.0f : hail);
    rainCore = std::max(rainCore, rain);
    w.severity = std::max(w.severity, std::clamp(sev, 0.0f, 1.0f));
    if (c.kind == CellKind::Supercell)
        w.tornadic = std::max(w.tornadic, std::clamp(sev, 0.0f, 1.0f) * smooth(0.6f, 0.9f, c.severity));
    w.gustFront = std::max(w.gustFront, std::clamp(gust * c.severity, 0.0f, 1.0f));
    w.stormWind += glm::vec3(outflow.x, 0.0f, outflow.y);
    float perMinute = 0.0f;
    if (c.kind == CellKind::Thunderstorm) perMinute = 5.0f;
    else if (c.kind == CellKind::Supercell) perMinute = 14.0f;
    else if (c.kind == CellKind::SquallLine) perMinute = 25.0f * tower;
    else if (c.kind == CellKind::Tropical) perMinute = 3.0f * tower;
    w.lightningRate += perMinute * s * s * c.severity * (c.line() || c.kind == CellKind::Tropical ? 1.0f : smooth(2.0f * c.radius, c.radius, glm::length(d)));
}

WeatherSystem::Turbulence WeatherSystem::turbulenceAt(glm::vec3 p3, float inCloud) const
{
    // Where the bumps come from (FAA AC 00-24C "Thunderstorms", AC 00-45 Aviation
    // Weather Services; ICAO EDR reporting):
    //  - thunderstorms: severe in and under the core, moderate out to ~2x its
    //    size (the FAA says give a severe storm 20 nm; our island-scale cells are
    //    smaller, so the falloff goes with the cell's own radius), worst at mid
    //    levels and under the anvil; the gust front's shear near the ground;
    //  - flying in cumulus: light to moderate, more in towering cloud;
    //  - mechanical: low down in a strong wind, over a city's roofs and in the
    //    lee of the Ironbacks (rotor under mountain waves);
    //  - thermals: light, low, on hot sunny afternoons (not modelled: summer haze does that job).
    Turbulence t;
    const glm::vec2 p(p3.x, p3.z);
    const float agl = p3.y - (m_geo.groundHeight ? m_geo.groundHeight(p) : 0.0f);
    float edr = 0.03f; // clear air
    for (const Cell& c : m_cells) {
        float d;
        if (c.line()) {
            const glm::vec2 a = c.pos - c.axis * c.length * 0.5f, b = c.pos + c.axis * c.length * 0.5f;
            const glm::vec2 ab = b - a;
            const float u = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1.0f), 0.0f, 1.0f);
            d = glm::length(p - (a + ab * u));
        } else {
            d = glm::length(p - c.pos);
        }
        const float x = d / std::max(c.radius, 200.0f);
        if (x > 2.5f)
            continue;
        const float convective = c.kind == CellKind::Shower ? 0.25f : c.kind == CellKind::LakeBand || c.kind == CellKind::Front ? 0.35f : 1.0f;
        const float core = 0.15f + 0.65f * c.severity; // a severe storm's core: EDR ~0.8
        const float near = 1.0f - smooth(0.6f, 2.5f, x);
        // Worst in the middle levels of the storm (3-8 km), less near the ground (but the gust front, below).
        const float level = 0.55f + 0.45f * smooth(300.0f, 3000.0f, agl) * (1.0f - 0.4f * smooth(9000.0f, 13000.0f, p3.y));
        edr = std::max(edr, core * near * level * convective * c.strength());
    }
    const WeatherHere w = at(p3);
    // The gust front: violent shear in the lowest kilometre.
    edr = std::max(edr, 0.6f * w.gustFront * (1.0f - smooth(300.0f, 1200.0f, agl)));
    // In cloud: cumulus is bumpy, towering cumulus more.
    edr = std::max(edr, inCloud * (0.12f + 0.25f * w.towering) + 0.05f * w.stratus * inCloud);
    // Mechanical, low down in a strong wind: over the city's roofs, and in the lee of the mountains.
    const float u = glm::length(glm::vec2(w.wind.x, w.wind.z));
    const float low = 1.0f - smooth(100.0f, 800.0f, agl);
    const float rough = urbanAt(p) * 0.8f + 0.2f;
    float mech = low * rough * smooth(6.0f, 20.0f, u) * 0.3f;
    if (m_geo.mountains)
        mech = std::max(mech, m_geo.mountains(p - glm::normalize(glm::vec2(w.wind.x, w.wind.z) + glm::vec2(1e-3f, 0.0f)) * 3000.0f) *
                                  smooth(10.0f, 25.0f, u) * 0.5f * (1.0f - smooth(1500.0f, 4500.0f, agl)));
    edr = std::max(edr, mech);
    t.edr = std::clamp(edr, 0.0f, 1.2f);
    // The gust now: von Karman-ish, sigma_w ~ EDR^(2/3) L^(1/3) (L ~ 300 m:
    // EDR 0.5 gives ~4 m/s rms, a hard jolt for a light aircraft). Noise in space
    // (~100 m) and time (seconds), mostly vertical.
    const float sigma = std::pow(t.edr, 2.0f / 3.0f) * 6.7f;
    const float now = m_clock / std::max(timeScale, 0.01f);
    const auto n = [&](float a, uint32_t salt) {
        return (noise2(glm::vec2(p.x / 90.0f + now * 0.9f + a, p.y / 90.0f + p3.y / 60.0f), salt) - 0.5f) * 3.4f;
    };
    t.gust = glm::vec3(0.5f * n(3.1f, 71u), n(0.0f, 73u), 0.5f * n(7.7f, 79u)) * sigma;
    return t;
}

WeatherHere WeatherSystem::at(glm::vec3 p3) const
{
    const glm::vec2 p{p3.x, p3.z};
    const RegimeInfo& A = info(m_regime);
    const RegimeInfo& B = info(m_next);
    const float b = m_next == m_regime ? 0.0f : m_blend;
    WeatherHere w;
    // The sky between the cells, eased from one regime to the next.
    const float mtn = mountains(p);
    w.cloudCover = std::clamp(glm::mix(A.cover, B.cover, b) + 0.15f * mtn, 0.0f, 1.0f);
    w.stratus = glm::mix(A.stratus, B.stratus, b);
    w.towering = glm::mix(A.towering, B.towering, b) * (0.5f + 0.5f * mtn);
    w.cloudBase = glm::mix(A.cloudBase, B.cloudBase, b);
    // Widespread rain falls in drifting patches.
    const float patch = noise2(p / 4000.0f + glm::vec2(m_clock / 30000.0f, m_clock / 52000.0f), 17u) * 1.4f + 0.1f;
    w.rainRate = glm::mix(A.bgRain, B.bgRain, b) * patch * (1.0f + 0.6f * mtn);

    // Fog: in the low ground, thickest by the lake and at dawn, gone by early afternoon.
    {
        const float lowland = 1.0f - smooth(60.0f, 300.0f, p3.y);
        const float morning = 1.0f - smooth(9.0f, 13.0f, m_hour) * (1.0f - smooth(19.0f, 23.0f, m_hour));
        const float byLake = smooth(2500.0f, 0.0f, std::abs(shore(p)));
        const float base = glm::mix(A.fog, B.fog, b);
        const float banks = 0.6f + 0.8f * noise2(p / 1500.0f + glm::vec2(m_clock / 9000.0f, 0.0f), 29u);
        w.fog = std::clamp(base * (0.35f + 0.65f * morning) * (0.6f + 0.4f * byLake) * banks * lowland + 0.25f * base * mtn, 0.0f, 1.0f);
    }

    // The steady wind: the regime's, stronger on the lakeshore and the mountains,
    // with a lake breeze on summer afternoons.
    glm::vec2 wind = prevailingWind();
    const float shoreD = shore(p);
    wind *= 1.0f + 0.4f * mtn + 0.35f * smooth(3000.0f, 0.0f, std::abs(shoreD));
    if ((m_regime == Regime::Fair || m_next == Regime::Fair) && m_month >= 4 && m_month <= 7) {
        // Cooler by the lake: the cool lake air pushes inland about 1.5 km in the afternoon.
        const float afternoon = smooth(10.0f, 13.0f, m_hour) * (1.0f - smooth(18.0f, 20.0f, m_hour));
        const float strip = smooth(2500.0f, 200.0f, shoreD) * (inLake(p) ? 0.0f : 1.0f);
        const float sign = p.x < 3100.0f ? -1.0f : 1.0f; // the lake lies east of Shy Town
        // Summer S10: the breeze runs on the land-lake contrast (a 22 C May
        // afternoon over an 8 C lake drives a strong one) and wins over a light
        // offshore wind (Chicago's breeze front stalls once the gradient wind
        // tops ~7 m/s): inside the strip the wind turns to blow in off the water.
        const float contrast = smooth(2.0f, 10.0f, normalTemperature(m_day) + m_anomaly + 4.0f - lakeSurfaceTemperature(m_day));
        const float wins = (1.0f - smooth(5.0f, 9.0f, glm::length(wind))) * contrast;
        const float k = afternoon * strip * (m_regime == Regime::Fair ? 1.0f - b : b);
        const glm::vec2 breeze(sign * (2.0f + 3.0f * contrast), 0.0f);
        wind = glm::mix(wind + breeze * 0.6f, breeze, wins) * k + wind * (1.0f - k);
    }
    w.wind = glm::vec3(wind.x, 0.0f, wind.y);
    // The temperature before the precipitation (winter S1): it decides how much
    // water the air can drop, and whether it falls as rain or snow.
    const float t0 = dryTemperature(p3, w.cloudCover);
    const float cold = coldFactor(t0);
    const float lakeBoost = 1.0f + 0.8f * smooth(-2.0f, -12.0f, t0);
    w.rainRate *= cold;
    float rainCore = 0.0f;
    for (const Cell& c : m_cells)
        cellAt(c, p, w, rainCore, cold, lakeBoost);
    if (downpourOverride >= 0.0f) {
        w.rainRate = downpourOverride;
        w.cloudCover = std::max(w.cloudCover, smooth(0.0f, 4.0f, downpourOverride));
        w.stratus = std::max(w.stratus, smooth(2.0f, 20.0f, downpourOverride));
        w.severity = std::max(w.severity, 0.6f * smooth(10.0f, 80.0f, downpourOverride));
    }
    if (script.rain >= 0.0f) {
        w.rainRate = script.rain;
        w.snowRate = 0.0f;
        w.hail = 0.0f;
    }
    if (script.cloudCover >= 0.0f)
        w.cloudCover = script.cloudCover;
    // Rain or snow: precipitation cools the air toward its wet-bulb temperature
    // (melting and evaporating flakes take heat), so heavy precipitation turns
    // over to snow a degree or two above freezing. All snow at or below about
    // 0.3 C, all rain above about 2.2 C, sleet and wet snow between.
    {
        const float precip = w.rainRate;
        w.temperature = t0 - 1.6f * smooth(0.3f, 6.0f, precip) * smooth(-3.0f, 1.0f, t0) * (1.0f - smooth(6.0f, 9.0f, t0));
        w.snowFraction = smooth(2.2f, 0.3f, w.temperature); // what would fall here (0 with nothing falling too, by snowRate)
        w.snowRate = precip * w.snowFraction;
        w.rainRate = precip - w.snowRate;
    }
    w.cloudCover = std::clamp(w.cloudCover, 0.0f, 1.0f);
    // Summer S10: the air's moisture. The date's normal dew point, the air mass
    // (Gulf air ahead of fronts and in storms, dry air behind them, the arctic
    // air of a blizzard), the spell (a Midwest hot spell is a humid one), and
    // the lake breathing moisture into onshore air in the warm months; rain
    // brings the air close to saturation.
    {
        const auto off = [](Regime r) {
            switch (r) {
            case Regime::Overcast: return 1.0f;
            case Regime::Showery: return 1.5f;
            case Regime::Rainy: return 3.0f;
            case Regime::Thunderstorms: return 3.5f;
            case Regime::Squall: return 1.0f;
            case Regime::Fog: return 2.0f;
            case Regime::LakeEffect: return -3.0f;
            case Regime::Tropical: return 5.0f;
            case Regime::Blizzard: return -5.0f;
            default: return 0.0f;
            }
        };
        const float lakeT = lakeSurfaceTemperature(m_day);
        const float byLake = inLake(p) ? 1.0f : smooth(3000.0f, 0.0f, std::abs(shoreD));
        const glm::vec2 flat(w.wind.x, w.wind.z);
        // Onshore: the lake lies east of Shy Town, so air off it blows west (x < 0).
        const float onshore = smooth(0.5f, 3.0f, (p.x < 3100.0f ? -flat.x : flat.x));
        float dew = normalDewPoint(m_day) + 0.55f * m_anomaly + glm::mix(off(m_regime), off(m_next), b);
        dew += byLake * onshore * std::max(0.0f, lakeT - dew) * 0.25f; // evaporation off a warm lake
        const float wetAir = smooth(0.1f, 3.0f, w.rainRate + w.snowRate);
        dew = glm::mix(dew, w.temperature - 0.5f, wetAir);
        w.dewPoint = std::min(dew, w.temperature);
        w.humidity = relativeHumidity(w.temperature, w.dewPoint);
        // Lake fog (spring and early summer): warm, humid air flowing in over the
        // still-cold lake chills to its dew point and comes ashore as a grey bank,
        // thick over the water and the first kilometre or so of the city.
        // Over the water any warm air chills into it; ashore only what the wind
        // (the afternoon lake breeze, an east wind) carries in off the lake.
        const float carried = inLake(p) ? 1.0f : onshore;
        const float advect = smooth(0.5f, 4.0f, w.dewPoint - lakeT) * carried * (1.0f - wetAir * 0.5f);
        if (advect > 0.0f) {
            const float reach = inLake(p) ? 1.0f : smooth(1600.0f, 100.0f, shoreD);
            const float banks = 0.7f + 0.6f * noise2(p / 1200.0f + glm::vec2(m_clock / 6000.0f, m_clock / 9000.0f), 41u);
            const float lowland = 1.0f - smooth(80.0f, 260.0f, p3.y);
            w.fog = std::max(w.fog, std::clamp(advect * reach * banks * lowland, 0.0f, 1.0f));
        }
    }
    // Under heavy rain the cloud base comes right down.
    w.cloudBase = glm::mix(w.cloudBase, std::min(w.cloudBase, 450.0f), smooth(2.0f, 30.0f, w.rainRate));
    w.cloudBase = std::min(w.cloudBase, glm::mix(w.cloudBase, 150.0f, w.fog));
    // Winter look: snow falls from a low, flat stratus deck. Light snow ~600 m
    // up, heavy snow ~180 m: the tops of Shy Town's towers go into it (the
    // volumetric deck and the murk do the rest).
    {
        const float snowing = smooth(0.05f, 0.6f, w.snowRate);
        if (snowing > 0.0f) {
            const float deckBase = glm::mix(600.0f, 180.0f, smooth(0.3f, 2.5f, w.snowRate));
            w.cloudBase = glm::mix(w.cloudBase, std::min(w.cloudBase, deckBase), snowing);
            w.stratus = glm::mix(w.stratus, 1.0f, snowing * 0.9f);
            w.cloudCover = std::max(w.cloudCover, 0.75f + 0.25f * snowing);
        }
    }
    if (script.temperature > -1.0e8f)
        w.temperature = script.temperature;
    if (script.dewPoint > -1.0e8f || script.temperature > -1.0e8f) {
        w.dewPoint = std::min(script.dewPoint > -1.0e8f ? script.dewPoint : w.dewPoint, w.temperature);
        w.humidity = relativeHumidity(w.temperature, w.dewPoint);
    }
    if (script.windSet) {
        w.wind = glm::vec3(script.wind.x, 0.0f, script.wind.y);
        w.stormWind = glm::vec3(0.0f);
        w.gustFront = 0.0f;
    }
    // Gusts: a few seconds each rolling through, stronger in storms.
    const float now = m_clock / std::max(timeScale, 0.01f);
    const float g = noise2(glm::vec2(now * 0.45f + p.x * 0.02f, p.y * 0.02f + 40.0f), 3u) * 0.7f +
                    noise2(glm::vec2(now * 1.6f + p.y * 0.05f, p.x * 0.05f), 5u) * 0.3f;
    const float gustiness = script.gustiness >= 0.0f ? std::min(script.gustiness, 1.0f) * 0.9f : 0.45f + 0.25f * w.severity;
    w.wind *= (1.0f - gustiness) + 2.0f * gustiness * g;
    // Storm winds (outflow, gust fronts, a tropical storm's circulation) pulse less.
    w.wind += w.stormWind * (0.85f + 0.3f * g);
    w.wind *= 1.0f + 0.004f * std::max(p3.y - 20.0f, 0.0f); // more up high (rooftops, peaks)
    if (m_geo.shelter) {
        // Held back in the lee of buildings, turned and squeezed down the streets (W6a).
        const glm::vec2 local = m_geo.shelter(p3, glm::vec2(w.wind.x, w.wind.z));
        w.wind = glm::vec3(local.x, w.wind.y, local.y);
    }
    w.stormWind = glm::vec3(0.0f);
    if (hailOverride >= 0.0f) // the dev menu's / --hail's hail, whatever the storms say
        w.hail = hailOverride;
    return w;
}

float WeatherSystem::flashAt(glm::vec3 eye) const
{
    const float now = m_clock / std::max(timeScale, 0.01f);
    float total = 0.0f;
    for (const Flash& f : m_flashes) {
        const float a = now - f.time;
        if (a < 0.0f || a > 1.0f)
            continue;
        // 2-4 return strokes along the same channel, each a bright flicker.
        const int strokes = 2 + int(f.seed % 3u);
        float lit = 0.0f;
        for (int i = 0; i < strokes; ++i) {
            const float at = float(i) * (0.05f + 0.04f * float((f.seed >> (4 * i)) & 3u));
            if (a >= at)
                lit = std::max(lit, std::exp(-(a - at) / 0.045f) * (i == 0 ? 1.0f : 0.75f));
        }
        const float d = glm::length(f.pos - eye);
        total += lit * f.strength * (f.ground ? 1.0f : 0.55f) / (1.0f + (d / 2500.0f) * (d / 2500.0f));
    }
    return std::min(total, 1.5f);
}

std::vector<WeatherSystem::Thunder> WeatherSystem::thunderBetween(glm::vec3 ear, float from, float to) const
{
    std::vector<Thunder> out;
    for (const Flash& f : m_flashes) {
        const float d = glm::length(f.pos - ear);
        if (d > 25000.0f)
            continue;
        const float arrive = f.time + d / 343.0f;
        if (arrive > from && arrive <= to)
            out.push_back({d, f.strength, f.ground, f.pos});
    }
    return out;
}

// ---- Saving -------------------------------------------------------------------

void WeatherSystem::save(std::ostream& f) const
{
    const std::streamsize precision = f.precision(9);
    f << "weather " << int(m_regime) << ' ' << int(m_next) << ' ' << m_blend << ' ' << m_regimeAge << ' ' << m_regimeLen << ' '
      << m_clock << ' ' << m_month << ' ' << m_rng << ' ' << m_nextId << ' ' << m_day << ' ' << m_push << '\n';
    f << "wcanopy " << m_leafOn << '\n';
    for (const Cell& c : m_cells)
        f << "wcell " << c.id << ' ' << int(c.kind) << ' ' << c.pos.x << ' ' << c.pos.y << ' ' << c.vel.x << ' ' << c.vel.y << ' '
          << c.axis.x << ' ' << c.axis.y << ' ' << c.radius << ' ' << c.length << ' ' << c.peakRain << ' ' << c.severity << ' '
          << c.age << ' ' << c.life << ' ' << c.flashBudget << '\n';
    for (int i = 0; i < kTiles * kTiles; ++i) {
        const GroundWater& g = m_ground[i];
        if (g.wet > 0.001f || g.puddles > 0.001f || g.storage > 0.01f || g.film > 0.001f || g.porous > 0.001f || g.glass > 0.001f)
            f << "wground " << i << ' ' << g.wet << ' ' << g.puddles << ' ' << g.film << ' ' << g.storage << ' ' << g.porous << ' '
              << g.glass << ' ' << g.humid << '\n';
        if (g.snowWater > 0.01f || g.roadSnow > 0.01f || g.slush > 0.01f || g.ice > 0.001f || g.salt > 0.001f || g.berm > 0.01f)
            f << "wsnow " << i << ' ' << g.snowWater << ' ' << g.snowDepth << ' ' << g.fresh << ' ' << g.roadSnow << ' ' << g.slush << ' '
              << g.ice << ' ' << g.salt << ' ' << g.berm << '\n';
        if (g.soilFrost > 0.001f || g.mud > 0.001f)
            f << "wsoil " << i << ' ' << g.soilFrost << ' ' << g.mud << ' ' << g.soilThaw << '\n';
        if (g.leaves > 0.001f)
            f << "wleaf " << i << ' ' << g.leaves << ' ' << g.leafFresh << '\n';
    }
    f.precision(precision);
}

bool WeatherSystem::loadLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what;
    s >> what;
    if (what == "weather") {
        int r = 0, n = 0;
        uint64_t rng = 0;
        if (!(s >> r >> n >> m_blend >> m_regimeAge >> m_regimeLen >> m_clock >> m_month >> rng >> m_nextId))
            return true;
        m_regime = Regime(std::clamp(r, 0, int(Regime::Count) - 1));
        m_next = Regime(std::clamp(n, 0, int(Regime::Count) - 1));
        m_rng = rng;
        float day = 0.0f;
        if (s >> day) {
            setDayOfYear(day);
            s >> m_push;
        } else {
            setMonth(m_month); // an older save: the middle of its month
        }
        m_cells.clear();
        m_flashes.clear();
        for (GroundWater& g : m_ground)
            g = {};
        return true;
    }
    if (what == "wcell") {
        Cell c;
        int k = 0;
        if (s >> c.id >> k >> c.pos.x >> c.pos.y >> c.vel.x >> c.vel.y >> c.axis.x >> c.axis.y >> c.radius >> c.length >> c.peakRain >>
            c.severity >> c.age >> c.life) {
            c.kind = CellKind(std::clamp(k, 0, int(CellKind::Count) - 1));
            s >> c.flashBudget;
            m_cells.push_back(c);
        }
        return true;
    }
    if (what == "wground") {
        int i = -1;
        GroundWater g;
        if ((s >> i >> g.wet >> g.puddles >> g.film >> g.storage) && i >= 0 && i < kTiles * kTiles) {
            GroundWater& t = m_ground[i];
            t.wet = g.wet, t.puddles = g.puddles, t.film = g.film, t.storage = g.storage;
            if (s >> g.porous >> g.glass >> g.humid) // older saves stop at the storage
                t.porous = g.porous, t.glass = g.glass, t.humid = g.humid;
        }
        return true;
    }
    if (what == "wcanopy") {
        s >> m_leafOn;
        return true;
    }
    if (what == "wleaf") {
        int i = -1;
        float l = 0.0f, fr = 0.0f;
        if ((s >> i >> l >> fr) && i >= 0 && i < kTiles * kTiles)
            m_ground[i].leaves = l, m_ground[i].leafFresh = fr;
        return true;
    }
    if (what == "wsoil") {
        int i = -1;
        float frost = 0.0f, mud = 0.0f;
        if ((s >> i >> frost >> mud) && i >= 0 && i < kTiles * kTiles) {
            m_ground[i].soilFrost = frost, m_ground[i].mud = mud;
            s >> m_ground[i].soilThaw;
        }
        return true;
    }
    if (what == "wsnow") {
        int i = -1;
        GroundWater g;
        if ((s >> i >> g.snowWater >> g.snowDepth >> g.fresh >> g.roadSnow >> g.slush >> g.ice >> g.salt >> g.berm) && i >= 0 &&
            i < kTiles * kTiles) {
            GroundWater& t = m_ground[i];
            t.snowWater = g.snowWater, t.snowDepth = g.snowDepth, t.fresh = g.fresh, t.roadSnow = g.roadSnow;
            t.slush = g.slush, t.ice = g.ice, t.salt = g.salt, t.berm = g.berm;
        }
        return true;
    }
    return false;
}

} // namespace sandbox::weather
