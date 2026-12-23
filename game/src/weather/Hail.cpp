#include "weather/Hail.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sandbox::weather {

float hailFallSpeed(float d)
{
    // NWS table: 1" ~ 25 mph, 1.75" ~ 40 mph, 2.75" ~ 64 mph, 4" ~ 100 mph.
    return std::max(5.0f, 11.2f * d / 25.4f);
}

float hailMassKg(float d)
{
    const float r = d * 0.0005f; // m
    return 900.0f * 4.18879f * r * r * r;
}

float hailEnergy(float d)
{
    const float v = hailFallSpeed(d);
    return 0.5f * hailMassKg(d) * v * v;
}

float hailStonesPerM2s(float d)
{
    if (d <= 0.0f)
        return 0.0f;
    // ~13 a square metre a minute of 25 mm, ~1.2 of golf balls, a few an hour of softballs.
    return 300.0f * std::exp(-d / 8.0f) / 60.0f + 0.002f;
}

float hailFallPerM2s(float maxD)
{
    // The spread runs from about half the biggest size up (hailStoneSize): count from there.
    return maxD > 0.0f ? hailStonesPerM2s(0.6f * maxD) : 0.0f;
}

float hailStoneSize(float maxD, float u)
{
    // Exponential spectrum: most stones well under the biggest.
    return maxD * (0.45f + 0.55f * u * u);
}

float hailDentDepth(float e)
{
    if (e < 0.4f)
        return 0.0f;
    return std::min(0.0025f * std::sqrt(e), 0.03f);
}

float hailGlassBreak(float e)
{
    const float t = std::clamp((e - 4.0f) / 20.0f, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

CarTop carTopOf(const redline::MeshData& body)
{
    CarTop t;
    if (body.vertices.empty())
        return t;
    t.min = glm::vec2(1e9f), t.max = glm::vec2(-1e9f);
    for (const redline::Vertex& v : body.vertices) {
        t.min = glm::min(t.min, glm::vec2(v.position.x, v.position.z));
        t.max = glm::max(t.max, glm::vec2(v.position.x, v.position.z));
    }
    t.y.assign(size_t(t.nx * t.nz), std::numeric_limits<float>::quiet_NaN());
    t.glass.assign(size_t(t.nx * t.nz), 0);
    const glm::vec2 span = glm::max(t.max - t.min, glm::vec2(1e-3f));
    for (const redline::Vertex& v : body.vertices) {
        if (v.normal.y < 0.35f) // only surfaces facing up take the stones
            continue;
        const int i = std::clamp(int((v.position.x - t.min.x) / span.x * float(t.nx)), 0, t.nx - 1);
        const int k = std::clamp(int((v.position.z - t.min.y) / span.y * float(t.nz)), 0, t.nz - 1);
        float& y = t.y[size_t(k * t.nx + i)];
        if (std::isnan(y) || v.position.y > y) {
            y = v.position.y;
            t.glass[size_t(k * t.nx + i)] = redline::Material(int(v.material)) == redline::Material::CarGlass ? 1 : 0;
        }
    }
    return t;
}

bool carTopPoint(const CarTop& t, float u, float v, glm::vec3& out, bool& glass)
{
    if (!t.valid())
        return false;
    const int i = std::clamp(int(u * float(t.nx)), 0, t.nx - 1);
    const int k = std::clamp(int(v * float(t.nz)), 0, t.nz - 1);
    const float y = t.y[size_t(k * t.nx + i)];
    if (std::isnan(y))
        return false;
    out = glm::vec3(t.min.x + (t.max.x - t.min.x) * u, y, t.min.y + (t.max.y - t.min.y) * v);
    glass = t.glass[size_t(k * t.nx + i)] != 0;
    return true;
}

} // namespace sandbox::weather
