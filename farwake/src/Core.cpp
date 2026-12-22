#include "Core.h"

#include <glm/geometric.hpp>

#include <array>
#include <cstdio>

namespace farwake {

glm::vec3 hsv(float h, float s, float v)
{
    h = (h - std::floor(h)) * 6.0f;
    const float f = h - std::floor(h), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (int(h) % 6) {
    case 0: return {v, t, p};
    case 1: return {q, v, p};
    case 2: return {p, v, t};
    case 3: return {p, q, v};
    case 4: return {t, p, v};
    default: return {v, p, q};
    }
}
glm::vec3 toLinear(const glm::vec3& c) { return {std::pow(c.r, 2.2f), std::pow(c.g, 2.2f), std::pow(c.b, 2.2f)}; }

glm::dmat3 axesFor(const glm::dvec3& upIn, const glm::dvec3& ahead)
{
    const glm::dvec3 up = glm::normalize(upIn);
    glm::dvec3 z = -(ahead - up * glm::dot(ahead, up));
    if (glm::dot(z, z) < 1e-10)
        z = glm::cross(up, std::abs(up.x) < 0.7 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 0, 1));
    z = glm::normalize(z);
    return {glm::normalize(glm::cross(up, z)), up, z};
}

namespace {
inline uint32_t latticeHash(uint32_t s, int64_t x, int64_t y, int64_t z)
{
    uint32_t h = s ^ (uint32_t(x) * 0x8DA6B343u) ^ (uint32_t(y) * 0xD8163841u) ^ (uint32_t(z) * 0xCB1AB31Fu);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    return h ^ (h >> 15);
}
inline float grad(uint32_t h, float x, float y, float z)
{
    h &= 15u; // Perlin's twelve edges
    const float u = h < 8 ? x : y, v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}
inline float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
} // namespace

float noise3(uint32_t seed, double x, double y, double z)
{
    const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int64_t ix = int64_t(fx), iy = int64_t(fy), iz = int64_t(fz);
    const float rx = float(x - fx), ry = float(y - fy), rz = float(z - fz);
    const float u = fade(rx), v = fade(ry), w = fade(rz);
    auto g = [&](int a, int b, int c) { return grad(latticeHash(seed, ix + a, iy + b, iz + c), rx - float(a), ry - float(b), rz - float(c)); };
    const float x00 = lerp(g(0, 0, 0), g(1, 0, 0), u), x10 = lerp(g(0, 1, 0), g(1, 1, 0), u);
    const float x01 = lerp(g(0, 0, 1), g(1, 0, 1), u), x11 = lerp(g(0, 1, 1), g(1, 1, 1), u);
    return lerp(lerp(x00, x10, v), lerp(x01, x11, v), w) * 0.97f;
}

float fbm(uint32_t seed, const glm::dvec3& p, int octaves, float gain)
{
    float sum = 0, amp = 1, norm = 0;
    double f = 1;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * noise3(seed + uint32_t(i) * 101u, p.x * f, p.y * f, p.z * f);
        norm += amp;
        amp *= gain;
        f *= 2.03;
    }
    return sum / norm * 1.6f;
}

float ridged(uint32_t seed, const glm::dvec3& p, int octaves)
{
    float sum = 0, amp = 0.5f, prev = 1;
    double f = 1;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0f - std::abs(noise3(seed + uint32_t(i) * 131u, p.x * f, p.y * f, p.z * f)) * 1.5f;
        n = std::max(n, 0.0f);
        n *= n;
        sum += n * amp * prev;
        prev = n;
        amp *= 0.5f;
        f *= 2.07;
    }
    return clamp01(sum * 1.15f);
}

std::string makeName(uint64_t seed, int syllables)
{
    static const std::array<const char*, 40> a = {"va", "ke", "tho", "ri", "za", "mo", "el", "or", "su", "ny", "qua", "tel", "ba", "dra",
                                                  "isk", "ul", "fen", "ho", "ja", "lir", "me", "ox", "pra", "sha", "tu", "vey", "wen",
                                                  "xi", "yor", "cal", "du", "er", "ga", "in", "ko", "la", "ne", "py", "ro", "si"};
    static const std::array<const char*, 24> z = {"n", "s", "ra", "lis", "th", "on", "ar", "ia", "x", "dor", "mir", "us",
                                                  "eth", "un", "ka", "ros", "vel", "ne", "ta", "yx", "om", "il", "ash", "or"};
    Rng r(mix(seed, 77));
    const int n = syllables > 0 ? syllables : 1 + r.pick(2) + (r.chance(0.35f) ? 1 : 0);
    std::string s;
    for (int i = 0; i < n; ++i)
        s += a[size_t(r.pick(int(a.size())))];
    s += z[size_t(r.pick(int(z.size())))];
    s[0] = char(s[0] - 'a' + 'A');
    return s;
}

std::string withCommas(int64_t n)
{
    std::string d = std::to_string(std::abs(n));
    for (int i = int(d.size()) - 3; i > 0; i -= 3)
        d.insert(size_t(i), ",");
    return (n < 0 ? "-" : "") + d;
}

std::string distanceText(double m)
{
    char b[48];
    if (m < 1000)
        std::snprintf(b, sizeof b, "%.0f m", m);
    else if (m < 100000)
        std::snprintf(b, sizeof b, "%.1f km", m / 1000);
    else
        return withCommas(int64_t(m / 1000)) + " km";
    return b;
}

} // namespace farwake
