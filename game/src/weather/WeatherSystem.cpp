#include "WeatherSystem.h"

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
    };
    return table[int(r)];
}

const char* regimeName(Regime r)
{
    static const char* names[] = {"Fair", "Overcast", "Showery", "Rainy", "Thunderstorms", "Squall line", "Fog", "Lake effect", "Tropical storm"};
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

void WeatherSystem::stepGround(float dtw, float hour)
{
    const float h = m_geo.halfSize;
    const float tile = 2.0f * h / kTiles;
    const bool day = hour > 6.5f && hour < 19.5f;
    const float sunUp = day ? std::sin(std::clamp((hour - 6.5f) / 13.0f, 0.0f, 1.0f) * kPi) : 0.0f;
    for (int z = 0; z < kTiles; ++z)
        for (int x = 0; x < kTiles; ++x) {
            GroundWater& g = m_ground[z * kTiles + x];
            const glm::vec3 p{-h + (float(x) + 0.5f) * tile, 0.0f, -h + (float(z) + 0.5f) * tile};
            const WeatherHere w = at(p);
            const float mm = w.rainRate / 3600.0f * dtw; // mm fallen this step
            // Drying: about 40 minutes in sun and a breeze, hours under cloud, slowest at night.
            const float sun = sunUp * (1.0f - 0.8f * w.cloudCover);
            const float dryTime = 3600.0f * glm::mix(4.0f, 0.65f, sun) / (1.0f + 0.05f * glm::length(w.wind));
            if (w.rainRate > 0.2f)
                g.wet = std::min(1.0f, g.wet + mm / 0.5f); // half a millimetre soaks a surface
            else
                g.wet = std::max(0.0f, g.wet - dtw / dryTime);
            if (w.rainRate > 1.0f)
                g.puddles = std::min(1.0f, g.puddles + mm / 8.0f);
            else
                g.puddles = std::max(0.0f, g.puddles - dtw / (dryTime * 3.0f));
            const float target = roadFilmDepth(w.rainRate);
            g.film += (target - g.film) * std::min(1.0f, dtw / (target > g.film ? 90.0f : 240.0f));
            g.storage = std::max(0.0f, g.storage + mm - g.storage * dtw / (6.0f * 3600.0f) - 2.0f * dtw / 3600.0f);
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
            const float r = at(p).rainRate;
            g.wet = std::max(g.wet, smooth(0.1f, 1.0f, r));
            g.puddles = std::max(g.puddles, smooth(1.0f, 20.0f, r));
            g.film = roadFilmDepth(r);
            g.storage = std::max(g.storage, std::min(r * 0.5f, 40.0f));
        }
}

const GroundWater& WeatherSystem::groundAt(glm::vec3 p) const { return m_ground[tileOf({p.x, p.z})]; }

float WeatherSystem::groundWaterAt(glm::vec3 p) const { return smooth(15.0f, 50.0f, groundAt(p).storage); }

// ---- What the weather is at a place ------------------------------------------

void WeatherSystem::cellAt(const Cell& c, glm::vec2 p, WeatherHere& w, float& rainCore) const
{
    const float s = c.strength();
    if (s <= 0.0f)
        return;
    const glm::vec2 d = p - c.pos;
    const glm::vec2 move = glm::length(c.vel) > 0.01f ? glm::normalize(c.vel) : glm::vec2(1.0f, 0.0f);
    float cover = 0.0f, rain = 0.0f, sev = 0.0f, gust = 0.0f, tower = 0.0f, flat = 0.0f;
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
    w.cloudCover = 1.0f - (1.0f - w.cloudCover) * (1.0f - std::clamp(cover, 0.0f, 1.0f));
    w.stratus = std::max(w.stratus, flat);
    w.towering = std::max(w.towering, tower);
    w.rainRate += rain;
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
        wind += glm::vec2(sign * 4.0f, 0.0f) * afternoon * strip * (m_regime == Regime::Fair ? 1.0f - b : b);
    }
    w.wind = glm::vec3(wind.x, 0.0f, wind.y);
    float rainCore = 0.0f;
    for (const Cell& c : m_cells)
        cellAt(c, p, w, rainCore);
    w.cloudCover = std::clamp(w.cloudCover, 0.0f, 1.0f);
    // Under heavy rain the cloud base comes right down.
    w.cloudBase = glm::mix(w.cloudBase, std::min(w.cloudBase, 450.0f), smooth(2.0f, 30.0f, w.rainRate));
    w.cloudBase = std::min(w.cloudBase, glm::mix(w.cloudBase, 150.0f, w.fog));
    // Gusts: a few seconds each rolling through, stronger in storms.
    const float now = m_clock / std::max(timeScale, 0.01f);
    const float g = noise2(glm::vec2(now * 0.45f + p.x * 0.02f, p.y * 0.02f + 40.0f), 3u) * 0.7f +
                    noise2(glm::vec2(now * 1.6f + p.y * 0.05f, p.x * 0.05f), 5u) * 0.3f;
    const float gustiness = 0.45f + 0.25f * w.severity;
    w.wind *= (1.0f - gustiness) + 2.0f * gustiness * g;
    // Storm winds (outflow, gust fronts, a tropical storm's circulation) pulse less.
    w.wind += w.stormWind * (0.85f + 0.3f * g);
    w.wind *= 1.0f + 0.004f * std::max(p3.y - 20.0f, 0.0f); // more up high (rooftops, peaks)
    w.stormWind = glm::vec3(0.0f);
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
            out.push_back({d, f.strength, f.ground});
    }
    return out;
}

// ---- Saving -------------------------------------------------------------------

void WeatherSystem::save(std::ostream& f) const
{
    const std::streamsize precision = f.precision(9);
    f << "weather " << int(m_regime) << ' ' << int(m_next) << ' ' << m_blend << ' ' << m_regimeAge << ' ' << m_regimeLen << ' '
      << m_clock << ' ' << m_month << ' ' << m_rng << ' ' << m_nextId << '\n';
    for (const Cell& c : m_cells)
        f << "wcell " << c.id << ' ' << int(c.kind) << ' ' << c.pos.x << ' ' << c.pos.y << ' ' << c.vel.x << ' ' << c.vel.y << ' '
          << c.axis.x << ' ' << c.axis.y << ' ' << c.radius << ' ' << c.length << ' ' << c.peakRain << ' ' << c.severity << ' '
          << c.age << ' ' << c.life << ' ' << c.flashBudget << '\n';
    for (int i = 0; i < kTiles * kTiles; ++i) {
        const GroundWater& g = m_ground[i];
        if (g.wet > 0.001f || g.puddles > 0.001f || g.storage > 0.01f || g.film > 0.001f)
            f << "wground " << i << ' ' << g.wet << ' ' << g.puddles << ' ' << g.film << ' ' << g.storage << '\n';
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
        if ((s >> i >> g.wet >> g.puddles >> g.film >> g.storage) && i >= 0 && i < kTiles * kTiles)
            m_ground[i] = g;
        return true;
    }
    return false;
}

} // namespace sandbox::weather
