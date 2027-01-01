#include "trees/PlantKit.h"

#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::trees::kit {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {
constexpr float kTau = 6.2831853f;
}


// A grass blade: a thin arching strip of a few segments, both sides, wide at
// the foot and pointed at the tip.
void blade(MeshBuilder& mb, glm::vec3 foot, glm::vec2 dir, float height, float arch, float width, glm::vec3 base, glm::vec3 tip,
           int segments)
{
    const glm::vec3 out(dir.x, 0.0f, dir.y);
    const glm::vec3 side(-dir.y, 0.0f, dir.x);
    const int kSeg = segments;
    glm::vec3 prev = foot;
    float prevW = width;
    for (int k = 1; k <= kSeg; ++k) {
        const float t = float(k) / float(kSeg);
        const glm::vec3 p = foot + out * (arch * height * t * t) + glm::vec3(0, height * (t - 0.45f * arch * t * t), 0);
        const float w = width * (1.0f - t * 0.92f);
        const glm::vec3 c0 = glm::mix(base, tip, float(k - 1) / float(kSeg)), c1 = glm::mix(base, tip, t);
        const glm::vec3 a = prev - side * prevW, b = prev + side * prevW, c = p + side * w, d = p - side * w;
        const glm::vec3 n = glm::normalize(glm::cross(side, p - prev) + glm::vec3(0, 0.6f, 0));
        const uint32_t i0 = mb.vertex({a, n, c0, float(Material::Foliage)}), i1 = mb.vertex({b, n, c0, float(Material::Foliage)});
        const uint32_t i2 = mb.vertex({c, n, c1, float(Material::Foliage)}), i3 = mb.vertex({d, n, c1, float(Material::Foliage)});
        mb.addTriangle(i0, i1, i2);
        mb.addTriangle(i0, i2, i3);
        mb.addTriangle(i0, i2, i1);
        mb.addTriangle(i0, i3, i2);
        prev = p;
        prevW = w;
    }
}

// A seed head: a slim spike standing up off a stalk.
void spike(MeshBuilder& mb, glm::vec3 top, float length, float width, glm::vec3 colour, Random& rng)
{
    const float a = rng.range(0.0f, kTau);
    const glm::vec3 s(std::cos(a) * width, 0.0f, std::sin(a) * width);
    const glm::vec3 lean(rng.range(-0.08f, 0.08f), 1.0f, rng.range(-0.08f, 0.08f));
    const glm::vec3 b = top, t = top + lean * length;
    mb.quad(b - s, b + s, t + s * 0.3f, t - s * 0.3f, colour, Material::Foliage);
    mb.quad(b + s, b - s, t - s * 0.3f, t + s * 0.3f, colour, Material::Foliage);
}

// Small coloured dots over a shrub's outside: flowers, berries, hips, plums.
void dots(MeshBuilder& mb, Random& rng, glm::vec3 centre, glm::vec3 radii, int count, float size, glm::vec3 colour, float spread)
{
    for (int i = 0; i < count; ++i) {
        glm::vec3 d(rng.range(-1.0f, 1.0f), rng.range(-0.3f, 1.0f), rng.range(-1.0f, 1.0f));
        if (glm::length(d) < 0.3f)
            continue;
        d = glm::normalize(d) * rng.range(0.82f, 1.02f);
        const glm::vec3 p = centre + d * radii;
        const glm::vec3 n = glm::normalize(d / radii);
        glm::vec3 u = glm::normalize(glm::cross(n, glm::vec3(0.3f, 1.0f, 0.2f)));
        const glm::vec3 v = glm::cross(n, u);
        const float s = size * rng.range(0.7f, 1.3f);
        const glm::vec3 c = colour * rng.range(1.0f - spread, 1.0f + spread);
        // A little cross of two quads so it reads from every side.
        mb.quad(p - u * s, p + u * s, p + u * s + n * s * 0.4f + v * s, p - u * s + n * s * 0.4f + v * s, c, Material::Foliage);
        mb.quad(p - v * s, p + v * s, p + v * s + u * s, p - v * s + u * s, c, Material::Foliage);
    }
}

// Twigs: a few thin woody stems from the foot out to the crown's edge.
void stems(MeshBuilder& mb, Random& rng, glm::vec3 radii, int count, glm::vec3 colour)
{
    for (int i = 0; i < count; ++i) {
        const float a = rng.range(0.0f, kTau);
        const glm::vec3 to(std::cos(a) * radii.x * rng.range(0.4f, 0.95f), radii.y * rng.range(1.0f, 1.9f), std::sin(a) * radii.z * rng.range(0.4f, 0.95f));
        const glm::vec3 side = glm::normalize(glm::cross(to, glm::vec3(0, 1, 0)) + glm::vec3(0.001f)) * 0.015f;
        mb.quad(-side, side, to + side * 0.4f, to - side * 0.4f, colour, Material::Plain);
        mb.quad(side, -side, to - side * 0.4f, to + side * 0.4f, colour, Material::Plain);
    }
}

glm::vec3 seasonTint(Season s, glm::vec3 summer, glm::vec3 fall, glm::vec3 late)
{
    switch (s) {
    case Season::Spring: return summer * glm::vec3(1.15f, 1.2f, 0.85f);
    case Season::Summer: return summer;
    case Season::EarlyFall: return glm::mix(summer, fall, 0.35f);
    case Season::PeakFall: return fall;
    case Season::LateFall: return glm::mix(fall, late, 0.6f);
    default: return late;
    }
}

MeshData shrub(const ShrubForm& f, uint64_t seed, int variant)
{
    MeshBuilder mb;
    Random rng(seed);
    const float s = 0.85f + 0.12f * float(variant);
    const glm::vec3 radii = f.radii * s;
    stems(mb, rng, radii, f.leafShare < 0.3f ? 14 : 6, f.wood);
    mb.texture = -1;
    if (f.leafShare > 0.02f) {
        // Two or three overlapping masses, like a real shrub's lumpy outline.
        const int masses = 2 + variant % 2;
        for (int m = 0; m < masses; ++m) {
            const float a = rng.range(0.0f, kTau), d = rng.range(0.0f, 0.35f);
            const glm::vec3 off(std::cos(a) * radii.x * d, 0.0f, std::sin(a) * radii.z * d);
            leafMass(mb, off, radii * rng.range(0.7f, 0.9f), rng.next(), f.cell, f.card, f.leaf, f.density * f.leafShare);
        }
    }
    return std::move(mb.data());
}


} // namespace sandbox::trees::kit
