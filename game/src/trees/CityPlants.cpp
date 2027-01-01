#include "trees/CityPlants.h"

#include "Foliage.h"
#include "Random.h"
#include "Surfaces.h"
#include "trees/PlantKit.h"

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

bool leafy(Season s) { return s != Season::Winter; }
bool flowering(Season s) { return s == Season::Summer || s == Season::EarlyFall; }

// A leaf card lying on a surface (a clipped hedge face, a wall): facing out
// along `n`, jittered so the face reads as leaves, not a sheet.
void surfaceCard(MeshBuilder& mb, Random& rng, glm::vec3 at, glm::vec3 n, float size, int cell, glm::vec3 tint, float jitter = 0.55f)
{
    glm::vec3 facing = glm::normalize(n + glm::vec3(rng.range(-jitter, jitter), rng.range(-jitter, jitter) * 0.8f + 0.15f,
                                                    rng.range(-jitter, jitter)));
    glm::vec3 right = glm::cross(std::abs(facing.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), facing);
    right = glm::normalize(right);
    glm::vec3 up = glm::cross(facing, right);
    const float roll = rng.range(-0.9f, 0.9f);
    const glm::vec3 r2 = right * std::cos(roll) + up * std::sin(roll);
    const glm::vec3 u2 = up * std::cos(roll) - right * std::sin(roll);
    const float h = size * 0.5f * rng.range(0.8f, 1.15f);
    leafCard(mb, at, r2 * h, u2 * h, cell, glm::normalize(glm::mix(facing, n, 0.6f)), tint * rng.range(0.88f, 1.1f));
}

// A thin woody stick from a to b (both sides).
void stick(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float w, glm::vec3 colour, glm::vec3 across = glm::vec3(0))
{
    glm::vec3 side = glm::length(across) > 0.0f ? across : glm::cross(b - a, glm::vec3(0, 1, 0));
    if (glm::length(side) < 1e-4f)
        side = {1, 0, 0};
    side = glm::normalize(side) * w;
    mb.quad(a - side, a + side, b + side * 0.6f, b - side * 0.6f, colour, Material::Plain);
    mb.quad(a + side, a - side, b - side * 0.6f, b + side * 0.6f, colour, Material::Plain);
}

// ---- Hedges -------------------------------------------------------------------

MeshData hedge(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0x4ED6EULL, variant));
    // 0, 1 privet (half evergreen: thin and olive in winter), 2 boxwood (low,
    // dark, evergreen), 3 yew (needles, tall, very dark).
    const bool box = variant == 2, yew = variant == 3;
    const float L = kHedgeSegment * 0.5f + 0.08f, D = box ? 0.34f : yew ? 0.45f : 0.38f, H = box ? 0.7f : yew ? 1.45f : 1.15f;
    const int cell = yew ? 2 : 3;
    glm::vec3 tint = box ? glm::vec3(0.62f, 0.82f, 0.5f) : yew ? glm::vec3(0.5f, 0.66f, 0.55f) : glm::vec3(0.82f, 1.0f, 0.62f);
    float share = 1.0f;
    if (!box && !yew) {
        tint = seasonTint(season, tint, tint * glm::vec3(1.1f, 1.0f, 0.8f), glm::vec3(0.85f, 0.85f, 0.5f));
        if (season == Season::Winter)
            share = 0.35f;
        else if (season == Season::LateFall)
            share = 0.75f;
    } else if (season == Season::Winter) {
        tint *= glm::vec3(1.08f, 0.95f, 0.85f); // a winter bronze
    }
    // Woody stems at the foot, seen under and through a thin hedge.
    const glm::vec3 wood{0.32f, 0.26f, 0.2f};
    for (int i = 0; i < 7; ++i) {
        const glm::vec3 a(rng.range(-L * 0.9f, L * 0.9f), 0.0f, rng.range(-D * 0.5f, D * 0.5f));
        stick(mb, a, a + glm::vec3(rng.range(-0.15f, 0.15f), H * rng.range(0.5f, 0.9f), rng.range(-0.1f, 0.1f)), 0.012f, wood);
    }
    // The clipped faces (sides a little battered: wider at the foot, as
    // hedges are trimmed so their bottoms get light), the top rounded off.
    const float density = (yew ? 30.0f : 26.0f) * share;
    const float card = yew ? 0.4f : box ? 0.26f : 0.32f;
    auto face = [&](glm::vec3 c0, glm::vec3 du, glm::vec3 dv, glm::vec3 n, float area) {
        const int count = std::max(2, int(area * density));
        for (int i = 0; i < count; ++i) {
            const float u = rng.range(-1.0f, 1.0f), v = rng.unit();
            glm::vec3 p = c0 + du * u + dv * v;
            p += n * rng.range(-0.06f, 0.03f);
            surfaceCard(mb, rng, p, n, card, cell, tint * (0.8f + 0.25f * v));
        }
    };
    const float batter = 0.06f;
    face({0, 0.05f, D + batter}, {L, 0, 0}, {0, H - 0.1f, -batter}, {0, 0.08f, 1}, 2.0f * L * H);
    face({0, 0.05f, -D - batter}, {L, 0, 0}, {0, H - 0.1f, batter}, {0, 0.08f, -1}, 2.0f * L * H);
    // Segment ends (the hedge's own end, where the run stops: real but sparse).
    face({L, 0.05f, 0}, {0, 0, D}, {0, H - 0.1f, 0}, {1, 0.05f, 0}, 2.0f * D * H * 0.5f);
    face({-L, 0.05f, 0}, {0, 0, D}, {0, H - 0.1f, 0}, {-1, 0.05f, 0}, 2.0f * D * H * 0.5f);
    // Top: flat but soft at the shoulders.
    const int tops = std::max(3, int(2.0f * L * 2.0f * D * density * 1.3f));
    for (int i = 0; i < tops; ++i) {
        const float x = rng.range(-L, L), z = rng.range(-D, D);
        const float shoulder = 1.0f - std::pow(std::abs(z) / D, 4.0f) * 0.25f;
        surfaceCard(mb, rng, {x, H * shoulder + rng.range(-0.04f, 0.03f), z}, glm::normalize(glm::vec3(0, 1, z / D * 0.6f)), card, cell, tint * 1.08f);
    }
    // Inside: a few to fill the gaps when the sun is behind.
    leafMass(mb, {0, 0.1f, 0}, {L * 0.85f, H * 0.42f, D * 0.7f}, rng.next(), cell, card, tint * 0.6f, 10.0f * share);
    return std::move(mb.data());
}

// ---- Foundation shrubs ----------------------------------------------------------

MeshData foundation(int variant, Season season)
{
    ShrubForm f;
    const uint64_t seed = hashOf(0xF0DA7ULL, variant);
    switch (variant) {
    case 0: // spreading yew, clipped into a soft low mound
        f.radii = {0.85f, 0.5f, 0.7f};
        f.cell = 2;
        f.card = 0.42f;
        f.density = 42.0f;
        f.leaf = glm::vec3(0.52f, 0.68f, 0.56f) * (season == Season::Winter ? glm::vec3(1.05f, 0.95f, 0.85f) : glm::vec3(1.0f));
        break;
    case 1: // boxwood globe
        f.radii = {0.45f, 0.42f, 0.45f};
        f.cell = 3;
        f.card = 0.24f;
        f.density = 120.0f;
        f.leaf = glm::vec3(0.62f, 0.82f, 0.5f) * (season == Season::Winter ? glm::vec3(1.15f, 0.95f, 0.75f) : glm::vec3(1.0f));
        break;
    case 2: // burning bush: plain green all summer, then the scarlet-pink of October
        f.radii = {0.75f, 0.7f, 0.75f};
        f.cell = 3;
        f.card = 0.34f;
        f.density = 46.0f;
        f.leaf = seasonTint(season, {0.8f, 0.95f, 0.6f}, {3.6f, 0.45f, 0.75f}, {2.6f, 0.4f, 0.6f});
        f.leafShare = season == Season::Winter ? 0.0f : season == Season::LateFall ? 0.2f : 1.0f;
        f.wood = {0.36f, 0.3f, 0.26f}; // corky winged twigs
        break;
    default: // creeping juniper: a blue-green mat, plum-purple in winter
        f.radii = {1.0f, 0.26f, 0.85f};
        f.cell = 2;
        f.card = 0.36f;
        f.density = 60.0f;
        f.leaf = season == Season::Winter ? glm::vec3(1.05f, 0.72f, 0.85f) : glm::vec3(0.68f, 0.95f, 1.05f);
        break;
    }
    return shrub(f, seed, 1);
}

// ---- Hydrangea ------------------------------------------------------------------

MeshData hydrangea(int variant, Season season)
{
    const uint64_t seed = hashOf(0x4D2A6ULL, variant);
    ShrubForm f;
    f.radii = {0.7f, 0.5f, 0.7f};
    f.cell = 0;
    f.card = 0.42f;
    f.density = 36.0f;
    f.leaf = seasonTint(season, {0.85f, 1.05f, 0.72f}, {1.9f, 1.15f, 0.6f}, {1.6f, 0.9f, 0.55f});
    f.leafShare = season == Season::Spring ? 0.6f : season == Season::LateFall ? 0.2f : season == Season::Winter ? 0.0f : 1.0f;
    f.wood = {0.5f, 0.4f, 0.32f};
    MeshData d = shrub(f, seed, 1);
    if (season == Season::Spring)
        return d;
    MeshBuilder mb;
    mb.data() = std::move(d);
    Random rng(seed + 3);
    // The flower heads: white Annabelle, blue and pink mopheads, a lime panicle that ages to pink.
    static const glm::vec3 fresh[4] = {{0.95f, 0.96f, 0.9f}, {0.42f, 0.55f, 0.95f}, {0.95f, 0.5f, 0.72f}, {0.88f, 0.95f, 0.7f}};
    static const glm::vec3 aged[4] = {{0.72f, 0.82f, 0.55f}, {0.45f, 0.45f, 0.62f}, {0.72f, 0.42f, 0.48f}, {0.9f, 0.55f, 0.6f}};
    const glm::vec3 dry{0.55f, 0.44f, 0.32f};
    const glm::vec3 c = season == Season::Summer     ? fresh[variant]
                        : season == Season::EarlyFall ? glm::mix(fresh[variant], aged[variant], 0.6f)
                        : season == Season::PeakFall  ? aged[variant] * 0.85f
                                                      : dry; // dried heads stay on all winter
    const int heads = variant == 3 ? 12 : 16;
    for (int i = 0; i < heads; ++i) {
        const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * 0.6f;
        const glm::vec3 at(std::cos(a) * r, 0.85f + rng.range(-0.15f, 0.2f) - r * 0.35f, std::sin(a) * r);
        stick(mb, at * glm::vec3(0.3f, 0.0f, 0.3f), at, 0.008f, season == Season::Winter ? dry * 0.7f : glm::vec3(0.4f, 0.45f, 0.25f));
        const float hr = variant == 3 ? 0.08f : rng.range(0.09f, 0.13f);
        const glm::vec3 radii = variant == 3 ? glm::vec3(hr, hr * 2.4f, hr) : glm::vec3(hr, hr * 0.8f, hr); // panicles are cones
        dots(mb, rng, at, radii, variant == 3 ? 22 : 28, 0.022f, c * rng.range(0.9f, 1.05f), 0.07f);
    }
    return std::move(mb.data());
}

// ---- Perennials -----------------------------------------------------------------

MeshData perennial(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0x9E2E7ULL, variant));
    switch (variant) {
    case 0: { // hosta: a fountain of broad blue-green leaves; gone by November
        if (season == Season::LateFall || season == Season::Winter)
            return {};
        const glm::vec3 leaf = season == Season::PeakFall ? glm::vec3(2.6f, 1.9f, 0.5f)
                               : season == Season::EarlyFall ? glm::vec3(1.3f, 1.3f, 0.7f)
                                                             : glm::vec3(0.78f, 1.05f, 1.0f);
        const int n = season == Season::Spring ? 8 : 13;
        for (int i = 0; i < n; ++i) {
            const float a = float(i) / float(n) * kTau + rng.range(-0.2f, 0.2f);
            const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
            const float tilt = rng.range(0.5f, 0.95f);
            const glm::vec3 n2 = glm::normalize(out * std::sin(tilt) + glm::vec3(0, std::cos(tilt), 0));
            const glm::vec3 at = out * rng.range(0.18f, 0.3f) + glm::vec3(0, rng.range(0.22f, 0.34f), 0);
            glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), out));
            const glm::vec3 up = glm::cross(n2, right);
            leafCard(mb, at, right * 0.16f, up * 0.2f, 1, n2, leaf * rng.range(0.9f, 1.1f));
        }
        if (season == Season::Summer) // lavender flower scapes
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 top(rng.range(-0.15f, 0.15f), rng.range(0.6f, 0.75f), rng.range(-0.15f, 0.15f));
                stick(mb, {top.x * 0.3f, 0.1f, top.z * 0.3f}, top, 0.006f, {0.35f, 0.45f, 0.25f});
                dots(mb, rng, top - glm::vec3(0, 0.08f, 0), {0.03f, 0.08f, 0.03f}, 8, 0.02f, {0.65f, 0.55f, 0.85f}, 0.1f);
            }
        break;
    }
    case 1: { // daylily: arching straps, orange trumpets on bare stalks in July
        const glm::vec3 g = seasonTint(season, {0.3f, 0.48f, 0.18f}, {0.62f, 0.55f, 0.22f}, {0.42f, 0.34f, 0.22f});
        const bool down = season == Season::LateFall || season == Season::Winter;
        for (int i = 0; i < 34; ++i) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 tone = g * rng.range(0.85f, 1.12f);
            blade(mb, {rng.range(-0.08f, 0.08f), -0.02f, rng.range(-0.08f, 0.08f)}, {std::cos(a), std::sin(a)},
                  (down ? 0.3f : 0.6f) * rng.range(0.75f, 1.1f), down ? 0.9f : rng.range(0.45f, 0.8f), 0.02f, tone * 0.75f, tone * 1.1f);
        }
        if (season == Season::Summer)
            for (int i = 0; i < 6; ++i) {
                const glm::vec3 top(rng.range(-0.2f, 0.2f), rng.range(0.75f, 0.95f), rng.range(-0.2f, 0.2f));
                stick(mb, {0, 0, 0}, top, 0.006f, {0.3f, 0.42f, 0.18f});
                dots(mb, rng, top, glm::vec3(0.05f), 4, 0.045f, variant == 1 ? glm::vec3(0.95f, 0.45f, 0.1f) : glm::vec3(0.95f, 0.8f, 0.2f), 0.1f);
            }
        break;
    }
    case 2: { // purple coneflower: dark cones that stand through the winter
        const glm::vec3 g = seasonTint(season, {0.28f, 0.42f, 0.18f}, {0.45f, 0.35f, 0.2f}, {0.22f, 0.17f, 0.13f});
        for (int i = 0; i < 14; ++i) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 tone = g * rng.range(0.85f, 1.1f);
            blade(mb, {0, -0.02f, 0}, {std::cos(a), std::sin(a)}, 0.28f, 0.6f, 0.03f, tone * 0.8f, tone, 1);
        }
        if (season == Season::Spring)
            break;
        const int stalks = 10;
        for (int i = 0; i < stalks; ++i) {
            const glm::vec3 top(rng.range(-0.22f, 0.22f), rng.range(0.6f, 0.9f), rng.range(-0.22f, 0.22f));
            stick(mb, {top.x * 0.2f, 0, top.z * 0.2f}, top, 0.006f, season == Season::Winter || season == Season::LateFall ? glm::vec3(0.16f, 0.12f, 0.1f) : glm::vec3(0.3f, 0.4f, 0.2f));
            dots(mb, rng, top, glm::vec3(0.025f), 5, 0.02f, {0.25f, 0.13f, 0.06f}, 0.1f); // the cone
            if (flowering(season)) // drooping petals
                for (int k = 0; k < 10; ++k) {
                    const float b = float(k) / 10.0f * kTau;
                    const glm::vec3 o(std::cos(b), 0.0f, std::sin(b));
                    const glm::vec3 s(-o.z * 0.012f, 0.0f, o.x * 0.012f);
                    const glm::vec3 p0 = top + o * 0.02f, p1 = top + o * 0.075f - glm::vec3(0, 0.035f, 0);
                    const glm::vec3 pc = season == Season::Summer ? glm::vec3(0.85f, 0.35f, 0.6f) : glm::vec3(0.62f, 0.3f, 0.45f);
                    mb.quad(p0 - s, p0 + s, p1 + s, p1 - s, pc, Material::Foliage);
                    mb.quad(p0 + s, p0 - s, p1 - s, p1 + s, pc, Material::Foliage);
                }
        }
        break;
    }
    default: { // feather reed grass: an upright sheaf, plumes purple then wheat-gold all winter
        const glm::vec3 g = seasonTint(season, {0.32f, 0.46f, 0.2f}, {0.65f, 0.55f, 0.3f}, {0.62f, 0.52f, 0.35f});
        for (int i = 0; i < 40; ++i) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 tone = g * rng.range(0.85f, 1.12f);
            blade(mb, {rng.range(-0.06f, 0.06f), -0.02f, rng.range(-0.06f, 0.06f)}, {std::cos(a), std::sin(a)}, 0.65f * rng.range(0.8f, 1.1f),
                  rng.range(0.1f, 0.3f), 0.01f, tone * 0.75f, tone * 1.1f);
        }
        if (season != Season::Spring) {
            const glm::vec3 plume = season == Season::Summer ? glm::vec3(0.55f, 0.42f, 0.42f) : glm::vec3(0.78f, 0.66f, 0.42f);
            for (int i = 0; i < 18; ++i) {
                const glm::vec3 top(rng.range(-0.12f, 0.12f), rng.range(1.15f, 1.45f), rng.range(-0.12f, 0.12f));
                stick(mb, {top.x * 0.2f, 0, top.z * 0.2f}, top - glm::vec3(0, 0.25f, 0), 0.004f, plume * 0.8f);
                spike(mb, top - glm::vec3(0, 0.27f, 0), 0.3f, 0.016f, plume, rng);
            }
        }
        break;
    }
    }
    return std::move(mb.data());
}

// ---- Annual beds ----------------------------------------------------------------

MeshData flowers(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0xF10E7ULL, variant));
    const float W = 0.6f, D = 0.35f;
    // The bed: dark shredded-bark mulch.
    mb.quadXZ(-W - 0.08f, -D - 0.08f, W + 0.08f, D + 0.08f, 0.012f, {0.2f, 0.12f, 0.08f}, Material::Plain);
    auto spot = [&]() { return glm::vec3(rng.range(-W, W), 0.0f, rng.range(-D, D)); };
    switch (season) {
    case Season::Spring: { // tulips: a stem, two broad leaves, a cup
        static const glm::vec3 cup[4] = {{0.85f, 0.08f, 0.08f}, {0.95f, 0.8f, 0.12f}, {0.95f, 0.45f, 0.62f}, {0.55f, 0.2f, 0.6f}};
        for (int i = 0; i < 22; ++i) {
            const glm::vec3 p = spot();
            const float h = rng.range(0.32f, 0.45f);
            stick(mb, p, p + glm::vec3(0, h, 0), 0.006f, {0.3f, 0.45f, 0.2f});
            const float a = rng.range(0.0f, kTau);
            blade(mb, p, {std::cos(a), std::sin(a)}, 0.22f, 0.55f, 0.03f, {0.3f, 0.45f, 0.25f}, {0.4f, 0.55f, 0.3f}, 1);
            const glm::vec3 c = variant == 3 ? cup[rng.next() % 4u] : cup[variant] * rng.range(0.9f, 1.05f);
            const glm::vec3 top = p + glm::vec3(0, h, 0);
            for (int k = 0; k < 3; ++k) {
                const float b = float(k) / 3.0f * kTau + a;
                const glm::vec3 o(std::cos(b) * 0.025f, 0.0f, std::sin(b) * 0.025f), s(-o.z, 0.0f, o.x);
                mb.quad(top + o - s, top + o + s, top + o * 1.3f + s + glm::vec3(0, 0.06f, 0), top + o * 1.3f - s + glm::vec3(0, 0.06f, 0), c, Material::Foliage);
                mb.quad(top + o + s, top + o - s, top + o * 1.3f - s + glm::vec3(0, 0.06f, 0), top + o * 1.3f + s + glm::vec3(0, 0.06f, 0), c, Material::Foliage);
            }
        }
        break;
    }
    case Season::Summer:
    case Season::EarlyFall: { // bedding annuals: low leafy mounds covered in colour
        static const glm::vec3 a[4][2] = {{{0.85f, 0.1f, 0.12f}, {0.95f, 0.95f, 0.92f}},  // geraniums and alyssum
                                          {{0.98f, 0.62f, 0.08f}, {0.95f, 0.85f, 0.15f}},  // marigolds
                                          {{0.55f, 0.2f, 0.65f}, {0.9f, 0.45f, 0.75f}},    // petunias
                                          {{0.95f, 0.35f, 0.5f}, {0.95f, 0.95f, 0.95f}}};  // impatiens
        for (int i = 0; i < 9; ++i) {
            const glm::vec3 p = spot();
            const glm::vec3 r(0.16f, 0.12f, 0.16f);
            leafMass(mb, p, r, rng.next(), 3, 0.16f, {0.75f, 0.95f, 0.6f}, 160.0f);
            dots(mb, rng, p + glm::vec3(0, r.y, 0), r * 1.05f, 16, 0.025f, a[variant][rng.chance(0.65f) ? 0 : 1], 0.08f);
        }
        break;
    }
    case Season::PeakFall: { // garden mums: tight domes of bloom
        static const glm::vec3 mum[4] = {{0.85f, 0.42f, 0.1f}, {0.95f, 0.78f, 0.15f}, {0.55f, 0.12f, 0.2f}, {0.7f, 0.35f, 0.3f}};
        for (int i = 0; i < 5; ++i) {
            const glm::vec3 p = spot();
            const glm::vec3 r(0.2f, 0.17f, 0.2f);
            leafMass(mb, p, r * 0.9f, rng.next(), 3, 0.15f, {0.6f, 0.78f, 0.5f}, 140.0f);
            dots(mb, rng, p + glm::vec3(0, r.y, 0), r, 70, 0.02f, mum[(variant + i) % 4], 0.06f);
        }
        break;
    }
    case Season::LateFall: // killed by the frost: flattened brown stems
        for (int i = 0; i < 14; ++i) {
            const glm::vec3 p = spot();
            const float b = rng.range(0.0f, kTau);
            blade(mb, p, {std::cos(b), std::sin(b)}, 0.12f, 0.9f, 0.02f, {0.22f, 0.16f, 0.1f}, {0.32f, 0.24f, 0.15f}, 1);
        }
        break;
    default: break; // winter: bare mulch
    }
    return std::move(mb.data());
}

// ---- Crack weeds ------------------------------------------------------------------

MeshData crackWeed(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0xC7AC4ULL, variant));
    const bool dead = season == Season::Winter || season == Season::LateFall;
    const glm::vec3 g = dead ? glm::vec3(0.3f, 0.25f, 0.17f) : seasonTint(season, {0.3f, 0.46f, 0.18f}, {0.5f, 0.45f, 0.22f}, {0.35f, 0.3f, 0.2f});
    switch (variant) {
    case 0: // dandelion: a flat rosette, yellow heads, then clocks
        for (int i = 0; i < 9; ++i) {
            const float a = float(i) / 9.0f * kTau + rng.range(-0.3f, 0.3f);
            blade(mb, {0, 0.005f, 0}, {std::cos(a), std::sin(a)}, 0.06f, 2.2f, 0.022f, g * 0.85f, g * 1.1f, 2);
        }
        if (season == Season::Spring || season == Season::Summer)
            for (int i = 0; i < 3; ++i) {
                const glm::vec3 top(rng.range(-0.05f, 0.05f), rng.range(0.08f, 0.16f), rng.range(-0.05f, 0.05f));
                stick(mb, {0, 0, 0}, top, 0.003f, g);
                dots(mb, rng, top, glm::vec3(0.012f), 4, 0.016f, i == 2 && season == Season::Summer ? glm::vec3(0.92f) : glm::vec3(0.98f, 0.82f, 0.1f), 0.05f);
            }
        break;
    case 1: // crabgrass and plantain: a low sprawl
        for (int i = 0; i < 16; ++i) {
            const float a = rng.range(0.0f, kTau);
            blade(mb, {rng.range(-0.04f, 0.04f), 0, rng.range(-0.04f, 0.04f)}, {std::cos(a), std::sin(a)}, rng.range(0.1f, 0.16f),
                  rng.range(1.0f, 1.8f), 0.008f, g * 0.85f, g * 1.15f, 2);
        }
        break;
    case 2: // chicory: wiry branched stems with sky-blue flowers (July-September)
        for (int i = 0; i < 6; ++i) {
            const float a = rng.range(0.0f, kTau);
            blade(mb, {0, 0, 0}, {std::cos(a), std::sin(a)}, 0.1f, 1.4f, 0.015f, g * 0.85f, g, 1);
        }
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 top(rng.range(-0.12f, 0.12f), rng.range(0.35f, 0.6f) * (dead ? 0.7f : 1.0f), rng.range(-0.12f, 0.12f));
            stick(mb, {0, 0, 0}, top, 0.004f, g * 0.8f);
            if (flowering(season))
                dots(mb, rng, top * 0.75f, {0.06f, 0.15f, 0.06f}, 6, 0.02f, {0.5f, 0.65f, 0.98f}, 0.06f);
        }
        break;
    default: // a wiry grass tuft
        for (int i = 0; i < 14; ++i) {
            const float a = rng.range(0.0f, kTau);
            const glm::vec3 tone = g * rng.range(0.85f, 1.15f);
            blade(mb, {rng.range(-0.02f, 0.02f), 0, rng.range(-0.02f, 0.02f)}, {std::cos(a), std::sin(a)}, rng.range(0.15f, 0.28f) * (dead ? 0.7f : 1.0f),
                  rng.range(0.3f, 0.8f), 0.005f, tone * 0.8f, tone * 1.15f);
        }
        break;
    }
    return std::move(mb.data());
}

// ---- Vacant-lot weeds ---------------------------------------------------------------

MeshData tallWeeds(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0x7A11EULL, variant));
    const bool dead = season == Season::Winter || season == Season::LateFall;
    const glm::vec3 stem = dead ? glm::vec3(0.36f, 0.28f, 0.2f) : glm::vec3(0.3f, 0.42f, 0.2f);
    const glm::vec3 leaf = seasonTint(season, {0.32f, 0.48f, 0.2f}, {0.52f, 0.42f, 0.2f}, {0.35f, 0.27f, 0.18f});
    const float tall = variant == 3 ? 2.4f : variant == 2 ? 1.1f : 1.4f;
    const int stalks = variant == 3 ? 26 : variant == 2 ? 7 : 16;
    for (int i = 0; i < stalks; ++i) {
        const float r = std::sqrt(rng.unit()) * 0.55f, a = rng.range(0.0f, kTau);
        const glm::vec3 foot(std::cos(a) * r, -0.02f, std::sin(a) * r);
        const float h = tall * rng.range(0.7f, 1.1f) * (season == Season::Spring ? 0.45f : 1.0f);
        const glm::vec3 top = foot + glm::vec3(rng.range(-0.12f, 0.12f), h, rng.range(-0.12f, 0.12f));
        if (variant == 3) { // common reed: a cane with long leaves off it, a big feathery plume
            stick(mb, foot, top, 0.009f, stem);
            for (int k = 0; k < 4; ++k) {
                const float b = rng.range(0.0f, kTau);
                blade(mb, glm::mix(foot, top, 0.25f + 0.17f * float(k)), {std::cos(b), std::sin(b)}, 0.4f, 0.9f, 0.02f, leaf * 0.8f, leaf, 2);
            }
            if (season != Season::Spring) {
                const glm::vec3 plume = season == Season::Summer ? glm::vec3(0.42f, 0.3f, 0.32f) : glm::vec3(0.68f, 0.6f, 0.5f);
                dots(mb, rng, top + glm::vec3(0.05f, -0.1f, 0), {0.07f, 0.16f, 0.07f}, 14, 0.04f, plume, 0.1f);
            }
            continue;
        }
        stick(mb, foot, top, variant == 2 ? 0.012f : 0.006f, stem);
        if (!dead) // leaves up the stem
            for (int k = 0; k < (variant == 2 ? 2 : 5); ++k) {
                const float b = rng.range(0.0f, kTau);
                const glm::vec3 at = glm::mix(foot, top, 0.15f + 0.15f * float(k));
                if (variant == 2) { // burdock/thistle: big leaves low down
                    const glm::vec3 o(std::cos(b), 0.0f, std::sin(b));
                    leafCard(mb, at + o * 0.22f + glm::vec3(0, -0.05f, 0), glm::normalize(glm::cross(glm::vec3(0, 1, 0), o)) * 0.2f, o * 0.25f, 1,
                             glm::vec3(0, 1, 0), leaf * 1.6f);
                } else {
                    blade(mb, at, {std::cos(b), std::sin(b)}, 0.16f, 1.1f, 0.012f, leaf * 0.85f, leaf, 1);
                }
            }
        switch (variant) {
        case 0: // goldenrod: arching yellow plumes August-October, grey fluff in winter
            if (season == Season::Summer || season == Season::EarlyFall || season == Season::PeakFall)
                dots(mb, rng, top - glm::vec3(0, 0.12f, 0), {0.08f, 0.14f, 0.08f}, 18, 0.025f,
                     season == Season::PeakFall ? glm::vec3(0.75f, 0.62f, 0.2f) : glm::vec3(0.95f, 0.78f, 0.1f), 0.08f);
            else if (dead)
                dots(mb, rng, top - glm::vec3(0, 0.1f, 0), {0.07f, 0.12f, 0.07f}, 10, 0.025f, {0.62f, 0.58f, 0.52f}, 0.08f);
            break;
        case 1: // Queen Anne's lace: flat white umbels; curled brown "bird's nests" in winter
            if (season != Season::Spring) {
                const glm::vec3 c = flowering(season) ? glm::vec3(0.95f, 0.95f, 0.9f) : glm::vec3(0.4f, 0.32f, 0.24f);
                dots(mb, rng, top, {0.07f, 0.015f, 0.07f}, 16, 0.018f, c, 0.04f);
            }
            break;
        default: // thistle: purple brushes in summer, a few on the burdock's burrs
            if (flowering(season))
                dots(mb, rng, top, glm::vec3(0.03f), 4, 0.03f, {0.68f, 0.3f, 0.65f}, 0.1f);
            else if (season != Season::Spring)
                dots(mb, rng, top, glm::vec3(0.035f), 5, 0.025f, {0.35f, 0.27f, 0.2f}, 0.1f);
            break;
        }
    }
    // Grass and low weeds at the foot.
    for (int i = 0; i < 18; ++i) {
        const float a = rng.range(0.0f, kTau);
        const glm::vec3 tone = (dead ? glm::vec3(0.5f, 0.42f, 0.3f) : leaf) * rng.range(0.85f, 1.1f);
        blade(mb, {rng.range(-0.5f, 0.5f), -0.02f, rng.range(-0.5f, 0.5f)}, {std::cos(a), std::sin(a)}, rng.range(0.25f, 0.5f) * (dead ? 0.6f : 1.0f),
              rng.range(0.4f, 0.9f), 0.008f, tone * 0.8f, tone * 1.1f);
    }
    return std::move(mb.data());
}

// ---- Ivy ----------------------------------------------------------------------------

MeshData ivy(int variant, Season season)
{
    MeshBuilder mb;
    Random rng(hashOf(0x1F1EULL, variant));
    float W = 0.0f, H = 0.0f;
    ivyReach(variant, W, H);
    const bool english = variant == 3;
    // How far up the wall the leaves reach at height y (the patch's outline).
    // The patch's outline: a ragged top edge (each vine climbs as far as it
    // has got), the sides thinning out, a shape of its own per variant.
    const float phase = float(variant) * 1.7f;
    auto topAt = [&](float x) {
        const float u = std::clamp(std::abs(x) / (W * 0.5f), 0.0f, 1.0f);
        const float ragged = 0.78f + 0.12f * std::sin(x * 2.3f + phase) + 0.1f * std::sin(x * 5.1f - phase * 2.0f);
        float shape = 1.0f;
        switch (variant) {
        case 0: shape = 1.0f - 0.3f * u * u * u; break; // a tall sheet up the wall
        case 1: shape = 1.0f - 0.25f * u * u; break;   // a broad mat
        case 2: shape = 1.0f - 0.2f * u; break;        // a low sprawl
        default: shape = 1.0f - 0.4f * u * u; break;
        }
        return H * ragged * shape;
    };
    auto halfWidthAt = [&](float y) {
        float hw = W * 0.5f;
        while (hw > 0.2f && topAt(hw) < y)
            hw -= 0.15f;
        return hw;
    };
    // The vines: a few stems from the ground, forking as they climb.
    const glm::vec3 vine = english ? glm::vec3(0.3f, 0.26f, 0.2f) : glm::vec3(0.36f, 0.28f, 0.22f);
    const glm::vec3 n(0, 0, 1);
    const int roots = english ? 3 : 4;
    for (int r = 0; r < roots; ++r) {
        struct Tip { glm::vec2 p; float a; float w; };
        std::vector<Tip> tips{{{rng.range(-W * 0.2f, W * 0.2f), 0.0f}, 1.5708f + rng.range(-0.3f, 0.3f), 0.03f}};
        for (int step = 0; step < 26 && !tips.empty(); ++step) {
            std::vector<Tip> next;
            for (Tip t : tips) {
                const float len = rng.range(0.25f, 0.45f);
                const glm::vec2 q = t.p + glm::vec2(std::cos(t.a), std::sin(t.a)) * len;
                if (q.y > topAt(q.x) || std::abs(q.x) > W * 0.5f)
                    continue;
                stick(mb, {t.p.x, t.p.y, 0.012f}, {q.x, q.y, 0.012f}, t.w, vine, glm::cross(glm::vec3(q - t.p, 0.0f), n));
                Tip c{q, t.a + rng.range(-0.35f, 0.35f), std::max(0.006f, t.w * 0.93f)};
                c.a = std::clamp(c.a, 0.35f, 2.8f);
                next.push_back(c);
                if (rng.chance(0.22f) && next.size() < 14)
                    next.push_back({q, c.a + (rng.chance(0.5f) ? 0.7f : -0.7f), c.w * 0.75f});
            }
            tips.swap(next);
        }
    }
    // The leaves: flat on the wall, overlapping like shingles.
    glm::vec3 tint, tint2;
    float share = 1.0f;
    if (english) {
        tint = {0.62f, 0.8f, 0.58f};
        tint2 = {0.55f, 0.72f, 0.5f};
        if (season == Season::Winter)
            tint *= glm::vec3(1.1f, 0.92f, 0.85f);
    } else {
        switch (season) {
        case Season::Spring: tint = {1.25f, 1.3f, 0.8f}; tint2 = {1.6f, 1.0f, 0.6f}; share = 0.75f; break;  // new leaves, some red-tinged
        case Season::Summer: tint = {0.85f, 1.0f, 0.72f}; tint2 = {0.75f, 0.9f, 0.65f}; break;
        case Season::EarlyFall: tint = {0.95f, 0.95f, 0.65f}; tint2 = {3.0f, 0.6f, 0.45f}; break;
        case Season::PeakFall: tint = {3.4f, 0.5f, 0.42f}; tint2 = {2.4f, 0.35f, 0.65f}; break;           // scarlet to wine
        case Season::LateFall: tint = {2.2f, 0.4f, 0.55f}; tint2 = {1.9f, 0.85f, 0.5f}; share = 0.25f; break;
        default: share = 0.0f; break;
        }
    }
    if (share > 0.0f) {
        // A close mat of small leaves lying along the wall, overlapping like
        // shingles; the colours mixed leaf by leaf (in fall some still green,
        // most scarlet, some wine and orange).
        static const glm::vec3 fall[4] = {{3.0f, 0.45f, 0.35f}, {2.0f, 0.3f, 0.5f}, {3.1f, 1.05f, 0.3f}, {1.25f, 0.95f, 0.5f}};
        const float area = W * H * 0.62f;
        const int cards = int(area * (english ? 46.0f : 52.0f) * share);
        for (int i = 0, tries = 0; i < cards && tries < cards * 5; ++tries) {
            const float x = rng.range(-W * 0.5f, W * 0.5f);
            const float top = topAt(x);
            const float y = top * std::pow(rng.unit(), 0.85f);
            if (y > top - 0.35f && rng.chance(0.45f))
                continue; // ragged at the growing edge
            ++i;
            glm::vec3 c = rng.chance(0.5f) ? tint : tint2;
            if (!english && (season == Season::PeakFall || season == Season::LateFall))
                c = fall[rng.next() % 4u] * (season == Season::LateFall ? 0.75f : 1.0f);
            c *= 0.72f + 0.28f * (y / H); // the lower leaves in the shade of the upper
            const glm::vec3 at(x, y, rng.range(0.03f, english ? 0.1f : 0.13f));
            surfaceCard(mb, rng, at, glm::normalize(glm::vec3(0, -0.2f, 1)), english ? 0.22f : 0.24f, english ? 1 : 0, c, 0.3f);
        }
    }
    if (!english && season == Season::Winter) { // blue-black berries on the bare vines
        for (int i = 0; i < 40; ++i) {
            const float y = H * rng.unit();
            const float hw = halfWidthAt(y);
            dots(mb, rng, {rng.range(-hw, hw), y, 0.03f}, glm::vec3(0.02f), 3, 0.012f, {0.12f, 0.14f, 0.28f}, 0.1f);
        }
    }
    return std::move(mb.data());
}

} // namespace

void ivyReach(int variant, float& width, float& height)
{
    switch (variant) {
    case 0: width = 2.6f; height = 6.5f; break;
    case 1: width = 4.6f; height = 4.4f; break;
    case 2: width = 4.0f; height = 2.4f; break;
    default: width = 3.0f; height = 3.2f; break;
    }
}

MeshData buildCityPlant(CityPlant plant, int variant, Season season)
{
    switch (plant) {
    case CityPlant::Hedge: return hedge(variant, season);
    case CityPlant::Foundation: return foundation(variant, season);
    case CityPlant::Hydrangea: return hydrangea(variant, season);
    case CityPlant::Perennial: return perennial(variant, season);
    case CityPlant::Flowers: return flowers(variant, season);
    case CityPlant::CrackWeed: return crackWeed(variant, season);
    case CityPlant::TallWeeds: return tallWeeds(variant, season);
    case CityPlant::Ivy: return ivy(variant, season);
    default: return {};
    }
    (void)leafy;
}

} // namespace sandbox::trees
