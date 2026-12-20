#include "trees/CoastPlants.h"
#include "trees/PlantKit.h"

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

using namespace kit;

namespace {

constexpr float kTau = 6.2831853f;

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
