#include "weather/Breath.h"

#include "weather/WeatherSystem.h"

#include <redline/Renderer.h>

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kRv = 461.5f;          // J/(kg K), water vapour
constexpr float kBreathTemp = 33.0f;   // C, air leaving the nose (mouth a little warmer)
constexpr float kDropRadius = 1.5e-6f; // m: a breath cloud's droplets are 1-2 microns across
constexpr size_t kMaxPuffs = 1600;

float smooth01(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t nextRand(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float rand01(uint32_t& s) { return float(nextRand(s) & 0xffffff) / float(0x1000000); }

// How far the puff has mixed at `age`: the share of it still the source gas.
// A turbulent puff entrains air fast at first and ever more slowly (~ t^-1.5).
float mixFraction(float age, float tau) { return std::pow(1.0f + age / tau, -1.5f); }

} // namespace

float saturationVapour(float tempC)
{
    const float e = 611.2f * std::exp(17.62f * tempC / (243.12f + tempC)); // Pa (Magnus, over water)
    return e / (kRv * (tempC + 273.15f)) * 1000.0f;                       // g/m^3
}

float outsideHumidity(const WeatherHere& here)
{
    // The air's own (summer S10: from the dew point), raised in fog and cloud.
    float rh = std::max(here.humidity, 0.55f + 0.1f * here.cloudCover);
    rh = std::max(rh, 0.7f + 0.3f * std::clamp(here.fog, 0.0f, 1.0f));
    if (here.rainRate + here.snowRate > 0.05f)
        rh = std::max(rh, 0.9f + 0.05f * std::min(here.rainRate + here.snowRate, 1.0f));
    return std::clamp(rh, 0.2f, 1.0f);
}

float condensedWater(const OutsideAir& air, float sourceTemp, float sourceVapour, float f)
{
    const float outside = saturationVapour(air.temperature) * air.humidity;
    const float t = air.temperature + f * (sourceTemp - air.temperature);
    const float v = outside + f * (sourceVapour - outside);
    return std::max(v - saturationVapour(t), 0.0f);
}

float mostCondensed(const OutsideAir& air, float sourceTemp, float sourceVapour, float* atFraction)
{
    float best = 0.0f, at = 0.0f;
    for (int i = 1; i <= 64; ++i) {
        const float f = float(i) / 64.0f;
        const float c = condensedWater(air, sourceTemp, sourceVapour, f);
        if (c > best) {
            best = c;
            at = f;
        }
    }
    if (atFraction)
        *atFraction = at;
    return best;
}

float BreathSystem::breathShows(const OutsideAir& air)
{
    // The opacity of a breath's ~15 cm cloud at its whitest.
    const float lwc = mostCondensed(air, kBreathTemp, 0.95f * saturationVapour(kBreathTemp));
    const float beta = 3.0f * lwc * 1e-3f / (2.0f * 1000.0f * kDropRadius); // extinction, 1/m
    return 1.0f - std::exp(-beta * 0.15f);
}

void BreathSystem::begin()
{
    for (auto& [id, e] : m_emitters)
        e.seen = false;
}

void BreathSystem::person(uint32_t id, const glm::vec3& mouth, const glm::vec3& forward, const glm::vec3& velocity, float effort,
                          float breathPhase)
{
    auto [it, fresh] = m_emitters.try_emplace(id);
    Emitter& e = it->second;
    if (fresh) {
        e.seed = id * 2654435761u + 0x9e37u;
        e.phase = rand01(e.seed) * 2.0f * kPi; // everyone breathes in their own time
        e.lastSin = std::sin(e.phase);
    }
    e.exhaust = false;
    e.seen = true;
    e.at = mouth;
    e.dir = forward;
    e.velocity = velocity;
    e.effort = std::clamp(effort, 0.0f, 1.0f);
    e.outsidePhase = breathPhase;
}

void BreathSystem::exhaust(uint32_t id, const glm::vec3& tip, const glm::vec3& out, const glm::vec3& velocity, float flowLitres,
                           float tempC)
{
    auto [it, fresh] = m_emitters.try_emplace(id);
    Emitter& e = it->second;
    if (fresh)
        e.seed = id * 2246822519u + 0x51edu;
    e.exhaust = true;
    e.seen = true;
    e.at = tip;
    e.dir = out;
    e.velocity = velocity;
    e.flow = flowLitres;
    e.temp = tempC;
}

void BreathSystem::release(Emitter& e, float volumeLitres, float speed, const glm::vec3& dir, float tau)
{
    if (m_puffs.size() >= kMaxPuffs)
        return;
    Puff p;
    p.pos = e.at;
    // The jet's speed and the emitter's own motion, both relative to the air.
    p.jet = dir * speed + (e.velocity - m_air.wind);
    p.tau = tau * (0.8f + 0.4f * rand01(e.seed)) / (1.0f + 0.25f * glm::length(m_air.wind));
    p.r0 = std::cbrt(3.0f * volumeLitres * 1e-3f / (4.0f * kPi));
    p.radius = p.r0;
    p.wobble = rand01(e.seed) * 6.28f;
    if (e.exhaust) {
        p.srcTemp = e.temp;
        // ~12% water vapour by volume (petrol burnt in air), at the tip's temperature.
        p.srcVapour = std::min(0.12f * 101325.0f / (kRv * (e.temp + 273.15f)) * 1000.0f, saturationVapour(e.temp));
    } else {
        p.srcTemp = kBreathTemp + 1.5f * e.effort; // mouth breathing, harder: a little warmer
        p.srcVapour = 0.95f * saturationVapour(p.srcTemp);
    }
    m_puffs.push_back(p);
}

void BreathSystem::step(float dt, const OutsideAir& air)
{
    m_air = air;
    m_time += dt;
    // Nothing shows (and nothing is worth emitting) in warm, dry air.
    const bool cold = breathShows(air) > 0.004f ||
                      mostCondensed(air, 90.0f, 0.12f * 101325.0f / (kRv * 363.15f) * 1000.0f) > 0.02f;
    for (auto it = m_emitters.begin(); it != m_emitters.end();) {
        Emitter& e = it->second;
        if (!e.seen) {
            it = m_emitters.erase(it);
            continue;
        }
        ++it;
        if (!cold || dt <= 0.0f)
            continue;
        if (e.exhaust) {
            // A steady stream, released in slugs every 50 ms. Jet speed from the
            // flow through a ~68 mm tip.
            e.emitIn -= dt;
            while (e.emitIn <= 0.0f) {
                e.emitIn += 0.05f;
                const float speed = std::clamp(e.flow * 1e-3f / 0.0036f, 0.5f, 25.0f);
                glm::vec3 d = e.dir + glm::vec3(rand01(e.seed) - 0.5f, rand01(e.seed) * 0.3f, rand01(e.seed) - 0.5f) * 0.25f;
                release(e, e.flow * 0.05f, speed, glm::normalize(d), 0.12f);
            }
            continue;
        }
        // Breathing: ~14 a minute standing, ~24 walking fast, ~40 flat out;
        // half a litre a breath at rest, two and a half at a sprint.
        const float rate = (0.23f + 0.45f * e.effort) * (0.9f + 0.2f * float((e.seed >> 8) & 255u) / 255.0f);
        float s;
        if (e.outsidePhase >= 0.0f) {
            s = std::sin(e.outsidePhase);
        } else {
            e.phase += dt * 2.0f * kPi * rate;
            s = std::sin(e.phase);
        }
        const bool exhaling = s < e.lastSin; // the chest falling
        e.lastSin = s;
        if (!exhaling)
            continue;
        e.emitIn -= dt;
        if (e.emitIn > 0.0f)
            continue;
        // The exhale goes out in a few slugs (strongest in its middle).
        const float slug = 0.07f;
        e.emitIn = slug;
        const float tidal = 0.5f + 2.0f * e.effort;          // litres
        const float exhaleTime = 0.55f / std::max(rate, 0.1f); // a bit over half the cycle
        const float volume = tidal * slug / exhaleTime * (0.6f + 0.8f * (1.0f - std::abs(s)));
        const bool mouth = e.effort > 0.45f;
        // Through the nose: down and forward at ~1.5 m/s; through the mouth: forward, faster.
        glm::vec3 fwd = glm::length(e.dir) > 1e-3f ? glm::normalize(e.dir) : glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 d = mouth ? glm::normalize(fwd + glm::vec3(0.0f, -0.2f, 0.0f)) : glm::normalize(fwd * 0.7f + glm::vec3(0.0f, -0.7f, 0.0f));
        d = glm::normalize(d + glm::vec3(rand01(e.seed) - 0.5f, rand01(e.seed) - 0.5f, rand01(e.seed) - 0.5f) * 0.25f);
        release(e, volume, mouth ? 2.2f + 1.5f * e.effort : 1.4f, d, mouth ? 0.16f : 0.22f);
    }

    // The puffs: spread, slow to the wind, rise while warm, fade as they clear.
    const float outsideK = air.temperature + 273.15f;
    for (Puff& p : m_puffs) {
        p.age += dt;
        const float f = mixFraction(p.age, p.tau);
        // Momentum shared with all the air taken in: the jet slows as it mixes.
        const glm::vec3 rel = p.jet * f;
        const float warm = f * (p.srcTemp - air.temperature);
        p.rise += (9.81f * warm / outsideK - 3.0f * p.rise) * dt; // buoyancy against drag
        const float gust = 0.12f * glm::length(air.wind) + 0.05f;
        const glm::vec3 turb(std::sin(m_time * 2.1f + p.wobble) * gust, std::sin(m_time * 1.7f + p.wobble * 1.3f) * gust * 0.6f,
                             std::cos(m_time * 2.4f + p.wobble * 0.7f) * gust);
        p.pos += (air.wind + rel + glm::vec3(0.0f, p.rise, 0.0f) + turb * std::min(p.age * 3.0f, 1.0f)) * dt;
        p.radius = p.r0 * std::pow(f, -1.0f / 3.0f);
        const float lwc = condensedWater(air, p.srcTemp, p.srcVapour, f);
        const float beta = 3.0f * lwc * 1e-3f / (2.0f * 1000.0f * kDropRadius);
        // Optical depth through the puff (the slugs of one breath overlap into a
        // plume a few times longer than wide), softened as it first leaves (it is a jet,
        // not yet a cloud) and as the last of it evaporates.
        p.opacity = (1.0f - std::exp(-beta * 2.5f * p.radius)) * smooth01(0.0f, 0.05f, p.age);
        if (lwc <= 0.0f && p.age > 0.15f)
            p.cleared = true; // mixed past the saturation curve: gone for good
        if (p.age > 12.0f)
            p.cleared = true;
    }
    m_puffs.erase(std::remove_if(m_puffs.begin(), m_puffs.end(), [](const Puff& p) { return p.cleared; }), m_puffs.end());
}

void BreathSystem::draw(const redline::Mesh* puff, const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const
{
    if (!puff)
        return;
    for (const Puff& p : m_puffs) {
        if (p.opacity < 0.004f)
            continue;
        const glm::vec3 d = p.pos - eye;
        if (glm::dot(d, d) > 90.0f * 90.0f)
            continue;
        // The mesh is a unit ellipsoid (radius 0.5), drawn 2.5x the puff's own
        // radius: its soft, wispy edge (alpha falls off as N.V squared) carries
        // little, and the slugs of one breath blend into one plume.
        const float size = p.radius * 5.0f;
        // Never a white-out (Sunday night playtest: exhaust and breath covered the
        // screen): a puff thins as the camera nears it and is gone before the lens
        // is inside it, and even a thick one stays see-through.
        const float edge = std::sqrt(glm::dot(d, d)) - size * 0.5f;
        const float nearFade = smooth01(0.6f, 3.0f, edge);
        const float alpha = std::min(p.opacity * 0.9f, 0.45f) * nearFade;
        if (alpha < 0.004f)
            continue;
        redline::MeshInstance m;
        m.mesh = puff;
        m.rotation = glm::mat3(size);
        m.position = p.pos;
        m.params = glm::vec4(alpha, 1.0f, 0.0f, 288.0f); // y 1: a soft wisp
        out.push_back(m);
    }
}

void BreathSystem::logNear(const glm::vec3& at, float range) const
{
    int n = 0;
    for (const Puff& p : m_puffs) {
        const glm::vec3 d = p.pos - at;
        if (glm::length(d) > range || n >= 6)
            continue;
        ++n;
        std::fprintf(stderr, "[breath]   puff %+.2f %+.2f %+.2f age %.2f r %.3f op %.3f\n", d.x, d.y, d.z, p.age, p.radius, p.opacity);
    }
}

float BreathSystem::thickest() const
{
    float best = 0.0f;
    for (const Puff& p : m_puffs)
        best = std::max(best, p.opacity);
    return best;
}

void BreathSystem::clear()
{
    m_emitters.clear();
    m_puffs.clear();
}

} // namespace sandbox::weather
