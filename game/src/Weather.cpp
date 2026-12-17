#include "Weather.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox {

namespace {

float hash2(int x, int y)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

float noise2(glm::vec2 p)
{
    const glm::vec2 f = glm::floor(p), t = p - f;
    const glm::vec2 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), y = int(f.y);
    const float a = hash2(x, y), b = hash2(x + 1, y), c = hash2(x, y + 1), d = hash2(x + 1, y + 1);
    return glm::mix(glm::mix(a, b, u.x), glm::mix(c, d, u.x), u.y);
}

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

SkyHere skyAt(const glm::vec3& p, float time, float baseCloudCover)
{
    SkyHere s;
    // Big, slowly drifting patches of cloudier and clearer sky (tens of km across).
    const glm::vec2 q = glm::vec2(p.x, p.z) / 9000.0f + glm::vec2(time, time * 0.4f) / 7200.0f;
    const float patches = noise2(q) * 0.7f + noise2(q * 2.3f + glm::vec2(5.2f, 1.3f)) * 0.3f; // 0..1
    float cover = baseCloudCover + (patches - 0.5f) * 0.35f;
    // Clouds pile up against the mountains in the west, and the north is greyer.
    cover += 0.12f * smooth(-3000.0f, -6000.0f, p.x);
    cover += 0.06f * smooth(-2500.0f, -6500.0f, p.z);
    s.cloudCover = std::clamp(cover, 0.0f, 1.0f);
    s.cloudDensity = 1.0f;
    // The northern lights: from about the latitude of the northern towns, strongest at the north coast.
    s.aurora = smooth(-3000.0f, -6500.0f, p.z);
    return s;
}

void applyRegionalSky(const glm::vec3& camera, redline::Environment& env)
{
    const SkyHere s = skyAt(camera, env.time, env.cloudCover);
    env.cloudCover = s.cloudCover;
    env.cloudDensity = s.cloudDensity;
    env.aurora = s.aurora;
}

} // namespace sandbox
