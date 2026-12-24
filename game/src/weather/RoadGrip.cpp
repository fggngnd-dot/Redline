#include "weather/RoadGrip.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sandbox::weather {

namespace {

float smoothstep(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float hash2(int x, int y)
{
    uint32_t h = uint32_t(x) * 0x8DA6B343u ^ uint32_t(y) * 0xD8163841u ^ 0x1CE5EEDu;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / float(0xFFFFFF);
}

// Smooth value noise, 0..1, cells `cell` metres across.
float valueNoise(glm::vec2 p, float cell)
{
    const glm::vec2 q = p / cell;
    const int x = int(std::floor(q.x)), y = int(std::floor(q.y));
    const float fx = q.x - float(x), fy = q.y - float(y);
    const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(x, y), b = hash2(x + 1, y), c = hash2(x, y + 1), d = hash2(x + 1, y + 1);
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}

// Packed snow grips a little better the colder it is (no melt film on top).
float packedSnowFriction(float t) { return 0.24f + 0.12f * std::clamp((-t - 1.0f) / 14.0f, 0.0f, 1.0f); }

} // namespace

float iceFriction(float t)
{
    // At the melting point a film of water lubricates it (~0.07); in hard cold
    // it is dry and grips about three times better (~0.2 at -20 C).
    return 0.07f + 0.13f * std::clamp(-t / 20.0f, 0.0f, 1.0f);
}

bool blackIcePatch(glm::vec2 p, float fraction)
{
    if (fraction <= 0.0f)
        return false;
    if (fraction >= 1.0f)
        return true;
    // Two octaves: patches 6-12 m across, in the low and shaded spots.
    const float n = 0.7f * valueNoise(p, 9.0f) + 0.3f * valueNoise(p + glm::vec2(31.7f, -12.3f), 3.5f);
    // The noise piles up round 0.5: spread it back to an even 0..1 before comparing.
    const float even = smoothstep(0.15f, 0.85f, n);
    return even < fraction;
}

RoadGrip roadGrip(const RoadGripInput& in)
{
    const GroundWater& g = in.ground;
    const float t = g.air;
    const float v = std::abs(in.speed);
    RoadGrip r;
    float grip = 1.0f;
    float rolling = 0.0f;
    if (in.kind == Ground::Road) {
        // Wet asphalt: ~70% of dry.
        r.wet = std::clamp(g.wet, 0.0f, 1.0f);
        grip = 1.0f - 0.28f * r.wet;
        // Snow packed down by traffic (not yet plowed off).
        r.snow = smoothstep(0.0f, 2.5f, g.roadSnow);
        grip += (packedSnowFriction(t) - grip) * r.snow;
        rolling += 0.012f * r.snow;
        // Slush: grey, salted, half melted; drags at the tyres and throws spray.
        r.slush = smoothstep(0.0f, 1.5f, g.slush);
        grip += (0.45f - grip) * r.slush;
        rolling += std::min(0.006f * std::max(g.slush, 0.0f) * (1.0f + v / 15.0f), 0.06f);
        // Black ice, in patches: one wheel can be on it while the others grip.
        r.ice = std::clamp(g.ice, 0.0f, 1.0f);
        r.onIce = blackIcePatch(in.position, r.ice);
        if (r.onIce)
            grip = std::min(grip, iceFriction(t));
        // Hydroplaning: standing water from ~80 km/h, deep slush from ~65 km/h (it builds a wedge
        // in front of the tyre sooner than water does, but a town-speed drive through it doesn't).
        const float water = smoothstep(1.5f, 5.0f, g.film) * smoothstep(19.0f, 28.0f, v);
        const float slushPlane = 0.6f * smoothstep(0.5f, 3.0f, g.slush) * smoothstep(18.0f, 26.0f, v);
        r.planing = std::max(water, slushPlane);
        grip *= 1.0f - 0.85f * r.planing;
    } else if (in.kind == Ground::LakeIce) {
        // Lake ice (winter S5): smoother than any road glaze, slickest wet near
        // melting and under a film of thaw water; snow lying on it gives the
        // tread something to bite (packed by the wind, ~0.2-0.3).
        const float bare = iceFriction(t) * (0.85f - 0.25f * std::clamp(in.iceRot, 0.0f, 1.0f));
        r.snow = smoothstep(0.005f, 0.04f, in.iceSnow);
        grip = bare + (packedSnowFriction(t) * 0.9f - bare) * r.snow;
        rolling += 0.004f + std::min(0.3f * std::max(in.iceSnow - 0.03f, 0.0f), 0.1f);
        r.ice = 1.0f - r.snow;
        r.onIce = r.snow < 0.5f;
        r.wet = std::clamp(in.iceRot, 0.0f, 1.0f) * 0.6f;
    } else {
        // Off the road: wet ground is mud.
        r.wet = std::clamp(g.wet, 0.0f, 1.0f);
        grip = 1.0f - 0.35f * r.wet;
        // Loose snow over the ground: some grip (the tread packs it), and a
        // lot of drag once it is deeper than a few centimetres (the tyres sink
        // and push it ahead; past ~25 cm the car beaches on its belly).
        const float d = std::max(g.snowDepth, 0.0f);
        r.snow = smoothstep(0.0f, 0.04f, d);
        const float looseMu = 0.30f + 0.08f * std::clamp(g.fresh, 0.0f, 1.0f);
        grip += (looseMu - grip) * r.snow;
        rolling += 0.02f * r.snow + std::min(0.5f * std::max(d - 0.02f, 0.0f), 0.35f);
    }
    r.surface.grip = std::clamp(grip, 0.03f, 1.0f);
    r.surface.rolling = rolling;
    return r;
}

float expectedGrip(const GroundWater& ground)
{
    RoadGripInput in;
    in.ground = ground;
    in.ground.ice = 0.0f;
    const float clear = roadGrip(in).surface.grip;
    const float ice = std::clamp(ground.ice, 0.0f, 1.0f) * 0.6f;
    return clear + (std::min(clear, iceFriction(ground.air)) - clear) * ice;
}

WinterCaution winterCaution(float grip)
{
    WinterCaution c;
    const float g = std::clamp(grip, 0.0f, 1.0f);
    if (g >= 0.9f)
        return c;
    // Real drivers on snow keep to ~60% of the limit, on ice about half, and
    // brake gently and early (well inside what the road will give).
    c.speed = std::clamp(0.4f + 0.6f * g / 0.9f, 0.4f, 1.0f);
    c.braking = std::clamp(g * 1.1f, 0.25f, 1.0f);
    c.gap = 1.0f + 1.5f * (1.0f - c.braking);
    return c;
}

} // namespace sandbox::weather
