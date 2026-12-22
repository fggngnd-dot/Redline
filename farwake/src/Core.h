#pragma once
// Farwake: the small things everything else uses. Seeds and hashing (every
// world comes from numbers, never from files), double-precision places, and the
// moving frame the picture and the physics live in.
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace farwake {

constexpr double kPi = 3.14159265358979323846;

// ---- Seeds ----
inline uint64_t mix(uint64_t h, uint64_t v)
{
    uint64_t z = h ^ (v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2));
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
template <typename... Ts>
uint64_t hashOf(uint64_t seed, Ts... v)
{
    ((seed = mix(seed, uint64_t(int64_t(v)))), ...);
    return seed;
}
class Rng {
public:
    explicit Rng(uint64_t seed) : m_s(seed) {}
    uint64_t next() { return m_s = mix(m_s, 0x632BE59BD9B4E019ULL); }
    float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); } // [0, 1)
    float range(float a, float b) { return a + (b - a) * unit(); }
    int pick(int n) { return int((next() >> 33) % uint64_t(std::max(n, 1))); }
    bool chance(float p) { return unit() < p; }

private:
    uint64_t m_s;
};

// ---- Small maths ----
inline float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float smooth(float a, float b, float x)
{
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
glm::vec3 hsv(float h, float s, float v); // h in turns; result as given (use for sRGB colours)
glm::vec3 toLinear(const glm::vec3& srgb);
// Any axes with this up; `ahead` gives the forward (-Z) as near as it can.
glm::dmat3 axesFor(const glm::dvec3& up, const glm::dvec3& ahead);

// Where the picture and the physics happen: a point in the star system and
// three axes (Y = up near a planet). Everything that lasts is kept in system
// metres (doubles); this turns it into small floats round the player.
struct Frame {
    glm::dvec3 origin{0.0};
    glm::dmat3 axes{1.0}; // columns: the frame's X, Y, Z in the system
    glm::vec3 toLocal(const glm::dvec3& p) const { return glm::vec3(glm::transpose(axes) * (p - origin)); }
    glm::vec3 dirToLocal(const glm::dvec3& d) const { return glm::vec3(glm::transpose(axes) * d); }
    glm::dvec3 toWorld(const glm::vec3& p) const { return origin + axes * glm::dvec3(p); }
    glm::dvec3 dirToWorld(const glm::vec3& d) const { return axes * glm::dvec3(d); }
    glm::mat3 rotToLocal(const glm::dmat3& r) const { return glm::mat3(glm::transpose(axes) * r); }
};

// ---- Noise ---- (gradient noise on an integer lattice, exact at any distance)
float noise3(uint32_t seed, double x, double y, double z);                       // about -1 .. 1
float fbm(uint32_t seed, const glm::dvec3& p, int octaves, float gain = 0.5f);   // about -1 .. 1
float ridged(uint32_t seed, const glm::dvec3& p, int octaves);                   // 0 .. 1, sharp crests

// ---- Words ----
std::string makeName(uint64_t seed, int syllables = 0); // capitalised, two or three syllables by default
std::string distanceText(double metres);
std::string withCommas(int64_t n);

} // namespace farwake
