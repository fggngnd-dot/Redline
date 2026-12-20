#include "trees/CoastPlants.h"

#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::trees {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr float kTau = 6.2831853f;

// A grass blade: a thin arching strip of a few segments, both sides, wide at
// the foot and pointed at the tip.
void blade(MeshBuilder& mb, glm::vec3 foot, glm::vec2 dir, float height, float arch, float width, glm::vec3 base, glm::vec3 tip,
           int segments = 2)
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

MeshData duneGrass(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0xD0E5ULL, variant));
    // Blue-green and stiff in summer, gold-tan in fall, pale straw in winter.
    const glm::vec3 green = seasonTint(season, {0.30f, 0.42f, 0.29f}, {0.58f, 0.52f, 0.30f}, {0.62f, 0.56f, 0.42f});
    // A spread of clumps along a runner (beachgrass creeps through the sand by rhizomes).
    const int clumps = 5 + variant * 2;
    for (int c = 0; c < clumps; ++c) {
        const glm::vec3 at(rng.range(-1.1f, 1.1f), 0.0f, rng.range(-1.1f, 1.1f));
        const int blades = rng.range(8, 12);
        const float h = rng.range(0.55f, 0.95f) * (season == Season::Winter ? 0.8f : 1.0f);
        for (int b = 0; b < blades; ++b) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 tone = green * rng.range(0.85f, 1.12f);
            blade(mb, at + glm::vec3(rng.range(-0.06f, 0.06f), -0.05f, rng.range(-0.06f, 0.06f)), {std::cos(a), std::sin(a)},
                  h * rng.range(0.7f, 1.1f), rng.range(0.25f, 0.6f), 0.012f, tone * 0.75f, tone * 1.15f);
        }
        // Seed spikes from late summer on, bleached by winter.
        if (season != Season::Spring && rng.chance(season == Season::Summer ? 0.4f : 0.8f)) {
            const glm::vec3 seed = season == Season::Summer ? glm::vec3(0.55f, 0.5f, 0.32f) : glm::vec3(0.66f, 0.6f, 0.45f);
            for (int k = rng.range(1, 3); k > 0; --k) {
                const glm::vec3 top = at + glm::vec3(rng.range(-0.08f, 0.08f), h * rng.range(0.95f, 1.2f), rng.range(-0.08f, 0.08f));
                mb.quad(at - glm::vec3(0.006f, 0, 0), at + glm::vec3(0.006f, 0, 0), top + glm::vec3(0.004f, 0, 0), top - glm::vec3(0.004f, 0, 0),
                        seed * 0.9f, Material::Foliage);
                spike(mb, top, rng.range(0.16f, 0.26f), 0.018f, seed, rng);
            }
        }
    }
    return std::move(mb.data());
}

MeshData cordgrass(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0xC0D6ULL, variant));
    // A patch of the marsh's meadow: tall stems with leaves arching off them.
    const glm::vec3 green = seasonTint(season, {0.26f, 0.44f, 0.16f}, {0.66f, 0.55f, 0.24f}, {0.54f, 0.46f, 0.33f});
    const bool beaten = season == Season::LateFall || season == Season::Winter;
    const int n = 20 + variant * 4;
    const float tall = rng.range(0.9f, 1.4f);
    for (int i = 0; i < n; ++i) {
        const float r = std::sqrt(rng.unit()) * 1.25f, a = rng.range(0.0f, kTau);
        const glm::vec3 foot(std::cos(a) * r, -0.05f, std::sin(a) * r);
        const float h = tall * rng.range(0.7f, 1.15f) * (beaten ? 0.7f : 1.0f);
        const float b = rng.range(0.0f, kTau);
        const glm::vec3 tone = green * rng.range(0.85f, 1.12f);
        blade(mb, foot, {std::cos(b), std::sin(b)}, h, beaten ? rng.range(0.6f, 0.95f) : rng.range(0.15f, 0.4f), 0.016f, tone * 0.7f, tone * 1.1f);
        if (rng.chance(0.4f)) // a leaf arching off the stem
            blade(mb, foot + glm::vec3(0, h * 0.3f, 0), {-std::cos(b), -std::sin(b)}, h * 0.55f, 0.7f, 0.014f, tone * 0.8f, tone * 1.05f, 1);
        // Flower spikes from late summer.
        if ((season == Season::Summer || season == Season::EarlyFall || season == Season::PeakFall) && rng.chance(0.22f))
            spike(mb, foot + glm::vec3(0, h, 0), rng.range(0.14f, 0.24f), 0.014f, glm::vec3(0.6f, 0.55f, 0.36f), rng);
    }
    return std::move(mb.data());
}

struct ShrubForm {
    glm::vec3 radii{0.8f, 0.6f, 0.8f};
    int cell = 3;
    float card = 0.55f, density = 34.0f;
    glm::vec3 leaf{1.0f};
    float leafShare = 1.0f; // of the summer's leaves still on
    glm::vec3 wood{0.35f, 0.3f, 0.26f};
};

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

} // namespace

MeshData buildCoastPlant(CoastPlant plant, int variant, Season season)
{
    const uint64_t seed = hashOf(0xC0A57ULL, int(plant), variant);
    switch (plant) {
    case CoastPlant::DuneGrass: return duneGrass(variant, season);
    case CoastPlant::Cordgrass: return cordgrass(variant, season);
    case CoastPlant::Bayberry: {
        ShrubForm f;
        f.radii = {1.0f, 0.75f, 1.0f};
        f.leaf = seasonTint(season, {0.72f, 0.88f, 0.55f}, {0.8f, 0.85f, 0.5f}, {0.6f, 0.65f, 0.42f});
        f.leafShare = season == Season::Winter ? 0.45f : (season == Season::LateFall ? 0.7f : 1.0f); // half evergreen
        MeshData d = shrub(f, seed, variant);
        if (season != Season::Spring && season != Season::Summer) { // grey, waxy berries
            MeshBuilder mb;
            mb.data() = std::move(d);
            Random rng(seed + 5);
            dots(mb, rng, {0, f.radii.y, 0}, f.radii * 0.95f, 70, 0.025f, {0.6f, 0.62f, 0.62f}, 0.08f);
            return std::move(mb.data());
        }
        return d;
    }
    case CoastPlant::BeachPlum: {
        ShrubForm f;
        f.radii = {1.0f, 0.8f, 1.0f};
        f.cell = 0;
        f.card = 0.5f;
        f.leaf = seasonTint(season, {0.75f, 0.9f, 0.6f}, {3.0f, 0.8f, 0.35f}, {2.0f, 0.7f, 0.45f});
        f.leafShare = season == Season::Spring ? 0.25f : season == Season::LateFall ? 0.25f : season == Season::Winter ? 0.0f : 1.0f;
        f.wood = {0.3f, 0.24f, 0.22f};
        MeshData d = shrub(f, seed, variant);
        MeshBuilder mb;
        mb.data() = std::move(d);
        Random rng(seed + 7);
        if (season == Season::Spring) // smothered in white blossom before the leaves come
            dots(mb, rng, {0, f.radii.y, 0}, f.radii, 260, 0.035f, {0.95f, 0.93f, 0.9f}, 0.04f);
        else if (season == Season::EarlyFall) // ripe plums, dusty blue-purple
            dots(mb, rng, {0, f.radii.y, 0}, f.radii * 0.95f, 60, 0.03f, {0.3f, 0.12f, 0.3f}, 0.15f);
        return std::move(mb.data());
    }
    case CoastPlant::RugosaRose: {
        ShrubForm f;
        f.radii = {0.8f, 0.6f, 0.8f};
        f.cell = 1;
        f.card = 0.42f;
        f.density = 40.0f;
        f.leaf = seasonTint(season, {0.8f, 1.0f, 0.62f}, {3.2f, 1.6f, 0.4f}, {2.0f, 1.0f, 0.5f});
        f.leafShare = season == Season::LateFall ? 0.35f : season == Season::Winter ? 0.0f : 1.0f;
        f.wood = {0.4f, 0.3f, 0.25f};
        MeshData d = shrub(f, seed, variant);
        MeshBuilder mb;
        mb.data() = std::move(d);
        Random rng(seed + 9);
        if (season == Season::Spring || season == Season::Summer) { // magenta (some white) flowers
            const glm::vec3 petal = variant == 3 ? glm::vec3(0.95f, 0.93f, 0.92f) : glm::vec3(0.78f, 0.18f, 0.45f);
            dots(mb, rng, {0, f.radii.y, 0}, f.radii, season == Season::Summer ? 45 : 18, 0.045f, petal, 0.08f);
        }
        if (season == Season::Summer || season == Season::EarlyFall || season == Season::PeakFall || season == Season::LateFall ||
            season == Season::Winter) // fat red hips, staying on into winter
            dots(mb, rng, {0, f.radii.y, 0}, f.radii * 0.97f, season == Season::Summer ? 12 : 40, 0.03f, {0.75f, 0.12f, 0.06f}, 0.1f);
        return std::move(mb.data());
    }
    case CoastPlant::SeaGrape: {
        ShrubForm f;
        f.radii = {1.3f, 1.0f, 1.3f};
        f.cell = 1;
        f.card = 0.9f; // big round leathery leaves
        f.density = 16.0f;
        f.leaf = glm::vec3(0.78f, 0.95f, 0.55f) * (season == Season::Winter ? 0.9f : 1.0f);
        f.wood = {0.42f, 0.36f, 0.32f};
        MeshData d = shrub(f, seed, variant);
        // A few old leaves going red.
        Random rng(seed + 11);
        for (Vertex& v : d.vertices)
            if (v.material == float(Material::Leaves) && rng.chance(0.06f))
                v.color *= glm::vec3(2.2f, 0.7f, 0.5f);
        return d;
    }
    default: break;
    }
    return {};
}

} // namespace sandbox::trees
