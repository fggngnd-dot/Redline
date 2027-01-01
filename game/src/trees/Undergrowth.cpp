#include "trees/Undergrowth.h"

#include "GroundMeshes.h"
#include "Island.h"
#include "Random.h"
#include "Surfaces.h"
#include "World.h"
#include "coast/CoastFeatures.h"
#include "trees/Coast.h"
#include "trees/CityGreen.h"
#include "trees/CityPlants.h"
#include "trees/CoastPlants.h"
#include "trees/Fields.h"
#include "trees/Meadows.h"
#include "roads/RoadNetwork.h"
#include "trees/TreeField.h"
#include "trees/TreeSpots.h"
#include "wild/WildCountry.h"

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

// Autumn and winter colours (they multiply the plants' green: fern fronds
// are plain colour, shrubs and litter the leaf atlas's leaves).
glm::vec3 fernTint(Season s)
{
    switch (s) {
    case Season::Spring: return {0.85f, 1.2f, 0.75f};
    case Season::Summer: return {1.0f, 1.0f, 1.0f};
    case Season::EarlyFall: return {1.4f, 1.15f, 0.55f};   // yellowing
    case Season::PeakFall: return {3.1f, 1.15f, 0.4f};     // bracken gold-rust
    case Season::LateFall: return {2.2f, 0.75f, 0.45f};    // dead, brown
    default: return {1.7f, 0.6f, 0.5f};                    // winter: dark, flattened
    }
}

glm::vec3 shrubTint(Season s, int variant)
{
    // Variant 0 sumac (scarlet), 1 sassafras (orange), 2 hazel (yellow), 3 dogwood (wine red).
    static const glm::vec3 peak[kPlantVariants] = {{3.4f, 0.45f, 0.35f}, {3.4f, 1.2f, 0.3f}, {3.0f, 1.7f, 0.35f}, {2.4f, 0.55f, 0.7f}};
    switch (s) {
    // Leaves grown in the shade are darker and bluer than the atlas's sunlit green.
    case Season::Spring: return {0.95f, 1.1f, 0.75f};
    case Season::Summer: return {0.7f, 0.82f, 0.62f};
    case Season::EarlyFall: return glm::mix(glm::vec3(0.7f, 0.82f, 0.62f), peak[variant], 0.35f);
    case Season::PeakFall: return peak[variant];
    case Season::LateFall: return {1.8f, 0.85f, 0.55f};
    default: return {1.5f, 0.75f, 0.55f};
    }
}

// What lies on the forest floor: old brown litter all year, a fresh bright
// fall in October, wet and dark through winter.
glm::vec3 litterTint(Season s, bool needles, Random& rng)
{
    if (needles) // pine and spruce needles: rusty brown, whatever the month
        return glm::vec3(1.15f, 0.66f, 0.46f) * rng.range(0.38f, 0.55f); // dull brown duff, not orange
    static const glm::vec3 bright[4] = {{3.4f, 0.55f, 0.35f}, {3.6f, 1.25f, 0.3f}, {3.6f, 1.75f, 0.35f}, {2.4f, 0.9f, 0.45f}};
    const glm::vec3 old = glm::vec3(1.9f, 0.95f, 0.6f) * rng.range(0.55f, 0.8f);
    switch (s) {
    case Season::EarlyFall: return rng.chance(0.3f) ? bright[rng.next() % 4u] * 0.85f : old;
    case Season::PeakFall: return rng.chance(0.75f) ? bright[rng.next() % 4u] * rng.range(0.8f, 1.0f) : old;
    case Season::LateFall: return rng.chance(0.4f) ? bright[3] * 0.8f : old * 1.1f;
    case Season::Winter: return old * 0.75f;
    default: return old;
    }
}

// Colours every leafy vertex (plain colour or leaf card) by `tint`.
void tintLeaves(MeshData& d, glm::vec3 tint)
{
    for (Vertex& v : d.vertices)
        if (v.material == float(Material::Foliage) || v.material == float(Material::Leaves))
            v.color *= tint;
}

// Lays a plant down (dead bracken in winter): heights squashed toward the ground.
void flatten(MeshData& d, float keep)
{
    for (Vertex& v : d.vertices)
        v.position.y *= keep;
}

// Keeps only `share` of a shrub's leaf cards (each card is 4 triangles in a row).
void thinCards(MeshData& d, float share, uint64_t seed)
{
    Random rng(seed);
    std::vector<uint32_t> kept;
    kept.reserve(d.indices.size());
    for (size_t i = 0; i + 11 < d.indices.size(); i += 12)
        if (rng.chance(share) || (i + 12 >= d.indices.size() && kept.empty())) // at least one clings on
            kept.insert(kept.end(), d.indices.begin() + long(i), d.indices.begin() + long(i + 12));
    d.indices.swap(kept);
}

// One flat leaf card lying on the ground, tilted a little.
void groundCard(MeshBuilder& mb, glm::vec3 centre, float size, float yaw, float tilt, int cell, glm::vec3 colour)
{
    const glm::vec2 o(float(cell % 2) * 0.5f, float(cell / 2) * 0.5f);
    const glm::vec2 lo = o + glm::vec2(0.006f), hi = o + glm::vec2(0.494f);
    const glm::vec3 r(std::cos(yaw) * size, std::sin(tilt) * size * 0.5f, std::sin(yaw) * size);
    const glm::vec3 f(-std::sin(yaw) * size, std::sin(-tilt * 0.7f) * size * 0.5f, std::cos(yaw) * size);
    const glm::vec3 n = glm::normalize(glm::cross(f, r) + glm::vec3(0, 2.0f, 0));
    const glm::vec3 p[4] = {centre - r - f, centre + r - f, centre + r + f, centre - r + f};
    const glm::vec2 t[4] = {{lo.x, hi.y}, {hi.x, hi.y}, {hi.x, lo.y}, {lo.x, lo.y}};
    const float layer = float(surfaces().leaves);
    uint32_t idx[4];
    for (int i = 0; i < 4; ++i)
        idx[i] = mb.vertex(Vertex{p[i] + glm::vec3(0, 0.03f, 0), n, colour, float(Material::Leaves), t[i], layer});
    mb.addTriangle(idx[0], idx[2], idx[1]);
    mb.addTriangle(idx[0], idx[3], idx[2]);
}

// How a plant sits on its ground: litter lies flat along the slope, ferns
// and tufts lean half way with it (their fronds still reach for the light),
// shrubs and saplings grow straight up.
glm::mat3 plantFrame(const PlantSpot& s)
{
    const float follow = s.plant == Plant::Litter ? 1.0f
                         : (s.plant == Plant::Fern || s.plant == Plant::Tuft || s.plant == Plant::DuneGrass || s.plant == Plant::Cordgrass ||
                            s.plant == Plant::Bluestem || s.plant == Plant::Switchgrass || s.plant == Plant::Bulrush)
                             ? 0.5f
                             : 0.0f;
    const glm::vec3 up = glm::normalize(glm::vec3(-s.slope.x * follow, 1.0f, -s.slope.y * follow));
    const glm::vec3 x0(std::cos(s.yaw), 0.0f, -std::sin(s.yaw));
    const glm::vec3 x = glm::normalize(x0 - up * glm::dot(x0, up));
    return glm::mat3(x * s.scale, up * s.scale, glm::cross(x, up) * s.scale);
}

uint64_t key(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }

float blockDistance(glm::vec2 lo, glm::vec2 hi, glm::vec2 p)
{
    const glm::vec2 q = glm::clamp(p, lo, hi);
    return glm::length(p - q);
}

} // namespace

MeshData buildPlant(Plant plant, int variant, Season season, bool needleLitter)
{
    MeshBuilder mb;
    const uint64_t seed = hashOf(0x9A47ULL, int(plant), variant);
    switch (plant) {
    case Plant::Fern: {
        wild::fernPlant(mb, glm::vec3(0.0f), seed);
        MeshData d = std::move(mb.data());
        tintLeaves(d, fernTint(season));
        if (season == Season::LateFall)
            flatten(d, 0.6f);
        else if (season == Season::Winter)
            flatten(d, 0.22f);
        return d;
    }
    case Plant::Shrub: {
        wild::shrubPlant(mb, glm::vec3(0.0f), seed);
        mb.texture = -1;
        MeshData d = std::move(mb.data());
        tintLeaves(d, shrubTint(season, variant));
        if (season == Season::LateFall)
            thinCards(d, 0.45f, seed);
        else if (season == Season::Winter)
            thinCards(d, 0.15f, seed); // a few dead leaves hang on
        return d;
    }
    case Plant::Litter: {
        Random rng(seed + (needleLitter ? 7u : 0u));
        const int cards = 9;
        for (int i = 0; i < cards; ++i) {
            const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * 1.1f;
            const int cell = needleLitter ? 2 : (rng.chance(0.5f) ? 0 : 1);
            groundCard(mb, {std::cos(a) * r, 0.0f, std::sin(a) * r}, rng.range(0.35f, 0.6f), rng.range(0.0f, kTau),
                       rng.range(-0.25f, 0.25f), cell, litterTint(season, needleLitter, rng));
        }
        return std::move(mb.data());
    }
    case Plant::Tuft: {
        const float lush = season == Season::Summer || season == Season::Spring ? 1.0f - float(variant) * 0.15f
                           : season == Season::EarlyFall                        ? 0.45f
                                                                                : 0.05f;
        wild::tuftPlant(mb, glm::vec3(0.0f), seed, lush);
        MeshData d = std::move(mb.data());
        if (season == Season::Winter)
            flatten(d, 0.5f);
        return d;
    }
    default:
        if (int(plant) >= int(Plant::Bluestem) && plant != Plant::Count)
            return buildMeadowPlant(MeadowPlant(int(plant) - int(Plant::Bluestem)), variant, season);
        if (int(plant) >= int(Plant::Hedge) && plant != Plant::Count)
            return buildCityPlant(CityPlant(int(plant) - int(Plant::Hedge)), variant, season);
        if (int(plant) >= int(Plant::DuneGrass) && plant != Plant::Count)
            return buildCoastPlant(CoastPlant(int(plant) - int(Plant::DuneGrass)), variant, season);
        break;
    }
    return std::move(mb.data());
}

void undergrowthSpots(const World& w, const BlockPlan& b, std::vector<PlantSpot>& out)
{
    out.clear();
    if (b.kind == BlockKind::Urban || b.kind == BlockKind::Park || b.kind == BlockKind::Shore) {
        std::vector<TreeSpot> trees;
        wildTreeSpots(w, b, trees);
        cityPlantSpots(w, b, trees, out);
        return;
    }
    if (b.kind != BlockKind::Rural)
        return;
    const wild::WildCountry& wild = wild::wildCountry(w);
    const glm::vec2 lo{b.x0, b.z0}, hi{b.x1, b.z1};
    const glm::vec2 mid = (lo + hi) * 0.5f;
    const float cover = wild::forestCover(w, mid);
    const float mountain = w.island().mountainAmount(mid);
    std::vector<TreeSpot> trees;
    wildTreeSpots(w, b, trees);
    Random rng(hashOf(b.seed, 90));
    // The block and the open lanes beside it (the woods carry on across them).
    const glm::vec2 ground = wildGroundMin(w, b);
    const CoastGrid coastGrid = nearSaltCoast(w, mid) && w.island().heightAt(mid) < 90.0f ? CoastGrid(w, ground, hi) : CoastGrid();
    const bool coastal = coastGrid.any();
    const float area = (b.x1 - ground.x) * (b.z1 - ground.y) / ((b.x1 - b.x0) * (b.z1 - b.z0));
    const Farmland& fields = farmland(w);
    auto fits = [&](glm::vec2 p, float& h, float keepClear) {
        if (p.x < ground.x + 0.3f || p.y < ground.y + 0.3f || p.x > b.x1 - 0.3f || p.y > b.z1 - 0.3f)
            return false;
        h = groundAt(w, p);
        if (h < 0.6f || h > 640.0f || glm::length(w.island().slopeAt(p)) > 1.1f || w.island().inlandWater(p))
            return false;
        if (wild.trailDistance(p) < 1.6f || wild.nearPoi(p, 2.0f) || w.roads().onCorridor(p, 2.0f) || w.coast().clearing(p))
            return false;
        if (fields.fieldAt(p).valid())
            return false; // ploughed ground: the crops grow there (trees/Crops.h)
        if (coastal) { // sand, dunes, marsh and mangroves get the coast's own plants (coastPlantSpots)
            const CoastZone z = coastGrid.at(p).zone;
            if (z == CoastZone::Beach || z == CoastZone::Foredune || z == CoastZone::Marsh || z == CoastZone::KeyFringe ||
                z == CoastZone::KeyUpland)
                return false;
        }
        for (const TreeSpot& t : trees) { // not growing through a trunk
            const float clear = keepClear + t.trunkRadius;
            if (std::abs(t.base.x - p.x) < clear && std::abs(t.base.z - p.y) < clear && glm::length(glm::vec2(t.base.x, t.base.z) - p) < clear)
                return false;
        }
        return true;
    };
    auto spot = [&](glm::vec2& p, float& h, float keepClear) {
        p = {rng.range(ground.x + 0.5f, b.x1 - 0.5f), rng.range(ground.y + 0.5f, b.z1 - 0.5f)};
        return fits(p, h, keepClear);
    };
    // The woods' own mix, for saplings and what lies under them.
    auto nearestTree = [&](glm::vec2 p) -> const TreeSpot* {
        const TreeSpot* best = nullptr;
        float bd = 1e9f;
        for (const TreeSpot& t : trees) {
            const float d = glm::length(glm::vec2(t.base.x, t.base.z) - p);
            if (d < bd) {
                bd = d;
                best = &t;
            }
        }
        return bd < 14.0f ? best : nullptr;
    };
    auto add = [&](Plant plant, glm::vec2 p, float h, float scale) {
        PlantSpot s;
        s.plant = plant;
        s.base = {p.x, h - 0.03f, p.y};
        s.variant = uint8_t(rng.next() % uint32_t(kPlantVariants));
        s.yaw = rng.range(0.0f, kTau);
        s.scale = scale;
        const float e = 0.75f; // the slope right here (the island grid's own is 8 m coarse)
        s.slope = {(groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0))) / (2.0f * e),
                   (groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e))) / (2.0f * e)};
        if (const TreeSpot* t = nearestTree(p))
            s.species = t->species;
        else
            s.species = mountain > 0.1f ? Species::Spruce : Species::SugarMaple;
        out.push_back(s);
    };
    glm::vec2 p;
    float h;
    const float lowland = 1.0f - std::clamp((mountain - 0.2f) / 0.6f, 0.0f, 1.0f); // ferns thin out up high
    const int ferns = cover > 0.2f ? int(cover * 175.0f * area * (0.35f + 0.65f * lowland)) : 0;
    const int shrubs = int(cover * 55.0f * area) + rng.range(2, 6);
    const int saplings = cover > 0.25f ? int(cover * 16.0f * area) : 0;
    const int litter = cover > 0.2f ? int(cover * 110.0f * area) : 0;
    const int tufts = int((1.0f - cover) * 90.0f * area) + 8;
    out.reserve(size_t(ferns + shrubs + saplings + litter + tufts));
    for (int i = 0; i < ferns; ++i)
        if (spot(p, h, 0.6f)) {
            // Ferns grow in patches: a few more round each one.
            add(Plant::Fern, p, h, rng.range(0.8f, 1.3f));
            for (int k = rng.range(0, 3); k > 0; --k) {
                const glm::vec2 q = p + glm::vec2(rng.range(-1.6f, 1.6f), rng.range(-1.6f, 1.6f));
                float hq = 0.0f;
                if (fits(q, hq, 0.6f))
                    add(Plant::Fern, q, hq, rng.range(0.6f, 1.1f));
            }
        }
    for (int i = 0; i < shrubs; ++i)
        if (spot(p, h, 0.9f))
            add(Plant::Shrub, p, h - 0.05f, rng.range(1.0f, 1.9f));
    for (int i = 0; i < saplings; ++i)
        if (spot(p, h, 1.5f))
            add(Plant::Sapling, p, h - 0.05f, rng.range(0.12f, 0.3f));
    for (int i = 0; i < litter; ++i)
        if (spot(p, h, 0.3f))
            add(Plant::Litter, p, h, rng.range(0.8f, 1.6f));
    for (int i = 0; i < tufts; ++i)
        if (spot(p, h, 0.3f) && !(cover < 0.4f && rng.unit() < prairieAt(w, p))) // the prairie's own grasses there
            add(Plant::Tuft, p, h, rng.range(0.8f, 1.3f));
    if (coastal)
        coastPlantSpots(w, b, coastGrid, ground, trees, out);
    meadowPlantSpots(w, b, ground, trees, out);
}

void meadowPlantSpots(const World& w, const BlockPlan& b, glm::vec2 lo, const std::vector<TreeSpot>& trees, std::vector<PlantSpot>& out)
{
    const Island& isl = w.island();
    const glm::vec2 hi{b.x1, b.z1};
    // Is there any prairie or marsh to look for? (Most blocks: no, and quickly.)
    bool prairie = false, wet = false;
    float lowest = 1e9f;
    for (int k = 0; k < 9; ++k) {
        const glm::vec2 q = glm::mix(lo, hi, glm::vec2(0.1f + 0.4f * float(k % 3), 0.1f + 0.4f * float(k / 3)));
        prairie = prairie || prairieAt(w, q) > 0.0f;
        lowest = std::min(lowest, isl.heightAt(q));
    }
    wet = lowest < kWaterLevel + 3.0f;
    const glm::vec2 mid = (lo + hi) * 0.5f;
    for (const Island::Tarn& t : isl.tarns())
        wet = wet || glm::distance(mid, t.centre) < t.radius + 90.0f;
    if (!prairie && !wet)
        return;
    const wild::WildCountry& wild = wild::wildCountry(w);
    const Farmland& fields = farmland(w);
    const bool coastal = nearSaltCoast(w, mid);
    Random rng(hashOf(b.seed, 98));
    auto add = [&](Plant plant, glm::vec2 p, float h, float scale) {
        PlantSpot s;
        s.plant = plant;
        s.base = {p.x, h - 0.03f, p.y};
        s.variant = uint8_t(rng.next() % uint32_t(kPlantVariants));
        s.yaw = rng.range(0.0f, kTau);
        s.scale = scale;
        if (plant != Plant::WaterLily) {
            const float e = 0.75f;
            s.slope = {(groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0))) / (2.0f * e),
                       (groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e))) / (2.0f * e)};
        }
        out.push_back(s);
    };
    // A try every ~4 m2: the prairie's grass patches are two metres across.
    const int tries = int((hi.x - lo.x) * (hi.y - lo.y) / 4.0f);
    for (int k = 0; k < tries; ++k) {
        const glm::vec2 p{rng.range(lo.x + 0.4f, hi.x - 0.4f), rng.range(lo.y + 0.4f, hi.y - 0.4f)};
        const float roll = rng.unit();
        if (w.roads().onCorridor(p, 2.0f) || w.coast().clearing(p) || wild.trailDistance(p) < 1.5f || wild.nearPoi(p, 2.0f))
            continue;
        const float h = groundAt(w, p);
        Plant plant = Plant::Count;
        float scale = 1.0f, gap = 0.6f, base = h;
        if (fields.fieldAt(p).valid())
            continue; // ploughed ground (a field drained by its tiles)
        const WetHere wt = wet ? wetAt(w, p, h) : WetHere{};
        if (wt.water) {
            if (wt.marsh > 0.0f && roll < wt.marsh * 0.85f)
                plant = wt.depth < 0.35f && rng.chance(0.3f) ? Plant::Bulrush : Plant::Cattail, scale = rng.range(0.85f, 1.2f);
            else if (wt.still && wt.depth > 0.35f && wt.depth < 2.2f && roll < 0.3f)
                plant = Plant::WaterLily, base = wt.level + 0.05f, scale = rng.range(0.8f, 1.3f);
        } else if (wt.marsh > 0.02f && roll < wt.marsh) {
            const float pick = rng.unit();
            // Cattails in the wettest ground, sedge tussocks and bulrush toward the dry edge.
            plant = pick < 0.35f + 0.5f * wt.marsh ? Plant::Cattail : Plant::Bulrush;
            scale = rng.range(0.85f, 1.2f);
        } else if (prairie && h > 0.9f) {
            const float pr = prairieAt(w, p);
            if (roll < pr * 0.92f) {
                if (coastal) {
                    const CoastZone z = coastAt(w, p, h, false).zone;
                    if (z != CoastZone::None)
                        continue; // the coast's own plants
                }
                const float pick = rng.unit();
                plant = pick < 0.09f ? Plant::Forb : pick < 0.62f ? Plant::Bluestem : Plant::Switchgrass;
                scale = plant == Plant::Forb ? rng.range(0.8f, 1.2f) : rng.range(0.85f, 1.15f);
                gap = 0.9f;
            }
        }
        if (plant == Plant::Count)
            continue;
        if (glm::length(isl.slopeAt(p)) > 0.7f)
            continue;
        bool blocked = false;
        for (const TreeSpot& t : trees)
            if (std::abs(t.base.x - p.x) < 2.0f && std::abs(t.base.z - p.y) < 2.0f &&
                glm::length(glm::vec2(t.base.x, t.base.z) - p) < t.trunkRadius + gap) {
                blocked = true;
                break;
            }
        if (!blocked) {
            add(plant, p, base, scale);
            if (plant == Plant::WaterLily)
                out.back().base.y = base;
            else if (plant == Plant::Cattail) {
                // Cattails spread by their roots into thick stands.
                for (int n = rng.range(1, 4); n > 0; --n) {
                    const glm::vec2 q = p + glm::vec2(rng.range(-1.6f, 1.6f), rng.range(-1.6f, 1.6f));
                    if (q.x < lo.x || q.y < lo.y || q.x > hi.x || q.y > hi.y || w.roads().onCorridor(q, 2.0f) || wild.trailDistance(q) < 1.5f)
                        continue;
                    const float hq = groundAt(w, q);
                    const WetHere wq = wetAt(w, q, hq);
                    if (wq.marsh > 0.05f && wq.depth < 0.8f)
                        add(Plant::Cattail, q, hq, rng.range(0.85f, 1.2f));
                }
            } else if (plant == Plant::Forb) {
                // Forbs flower in a drift of their own kind.
                const uint8_t v = out.back().variant;
                for (int n = rng.range(0, 3); n > 0; --n) {
                    const glm::vec2 q = p + glm::vec2(rng.range(-2.0f, 2.0f), rng.range(-2.0f, 2.0f));
                    if (q.x < lo.x || q.y < lo.y || q.x > hi.x || q.y > hi.y || w.roads().onCorridor(q, 2.0f) || fields.fieldAt(q).valid() ||
                        wild.trailDistance(q) < 1.5f || w.coast().clearing(q))
                        continue;
                    add(Plant::Forb, q, groundAt(w, q), rng.range(0.75f, 1.15f));
                    out.back().variant = v;
                }
            }
        }
    }
}

void coastPlantSpots(const World& w, const BlockPlan& b, const CoastGrid& grid, glm::vec2 lo, const std::vector<TreeSpot>& trees,
                     std::vector<PlantSpot>& out)
{
    Random rng(hashOf(b.seed, 95));
    const wild::WildCountry& wild = wild::wildCountry(w);
    const float area = (b.x1 - lo.x) * (b.z1 - lo.y);
    auto add = [&](Plant plant, glm::vec2 p, float h, float scale, float yaw) {
        PlantSpot s;
        s.plant = plant;
        s.base = {p.x, h - 0.04f, p.y};
        s.variant = uint8_t(rng.next() % uint32_t(kPlantVariants));
        s.yaw = yaw;
        s.scale = scale;
        const float e = 0.75f;
        s.slope = {(groundAt(w, p + glm::vec2(e, 0)) - groundAt(w, p - glm::vec2(e, 0))) / (2.0f * e),
                   (groundAt(w, p + glm::vec2(0, e)) - groundAt(w, p - glm::vec2(0, e))) / (2.0f * e)};
        out.push_back(s);
    };
    // Grass every ~2.5 m where it grows thick (dune grass binding the dunes,
    // cordgrass in the marsh); shrubs in thickets behind the dunes.
    const int tries = int(area / 5.0f);
    for (int k = 0; k < tries; ++k) {
        const glm::vec2 p{rng.range(lo.x + 0.4f, b.x1 - 0.4f), rng.range(lo.y + 0.4f, b.z1 - 0.4f)};
        const float roll = rng.unit();
        const float yaw = rng.range(0.0f, kTau);
        const float h = groundAt(w, p);
        if (h < kWaterLevel + 0.1f || glm::length(w.island().slopeAt(p)) > 1.0f || w.island().inlandWater(p) || w.roads().onCorridor(p, 2.0f) ||
            w.coast().clearing(p) || wild.trailDistance(p) < 1.4f)
            continue;
        const CoastHere c = grid.at(p);
        if (h < 0.15f && c.zone != CoastZone::Marsh)
            continue; // the wet sand at the water's edge
        Plant plant = Plant::Count;
        float scale = 1.0f, gap = 0.5f;
        switch (c.zone) {
        case CoastZone::Beach:
            // The upper beach: a few pioneer clumps of beachgrass creeping down.
            if (h > 0.8f && roll < 0.05f)
                plant = Plant::DuneGrass, scale = rng.range(0.6f, 0.9f);
            break;
        case CoastZone::Foredune: {
            // Beachgrass all over the dunes, thinning on the blowouts;
            // rugosa rose creeping in at the back.
            const float back = std::clamp((c.shore - 90.0f) / 80.0f, 0.0f, 1.0f);
            if (roll < 0.06f * back)
                plant = Plant::RugosaRose, scale = rng.range(0.8f, 1.3f), gap = 1.4f;
            else if (roll < 0.85f)
                plant = Plant::DuneGrass, scale = rng.range(0.95f, 1.5f);
            break;
        }
        case CoastZone::BackDune: {
            // Thickets: bayberry, beach plum and rose in drifts (patchy, by a slow noise).
            const float patch = 0.5f + 0.5f * std::sin(p.x * 0.045f + std::sin(p.y * 0.03f) * 2.0f) * std::cos(p.y * 0.05f);
            const float thicket = 0.18f + 0.3f * patch;
            if (roll < thicket) {
                const float which = rng.unit();
                plant = which < 0.45f ? Plant::Bayberry : which < 0.75f ? Plant::BeachPlum : Plant::RugosaRose;
                scale = rng.range(0.85f, 1.5f);
                gap = 1.3f;
            } else if (roll < thicket + 0.3f) {
                plant = Plant::DuneGrass, scale = rng.range(0.7f, 1.1f); // the swale's grass between the thickets
            }
            break;
        }
        case CoastZone::Bluff:
            if (roll < 0.1f)
                plant = Plant::Bayberry, scale = rng.range(0.7f, 1.2f), gap = 1.3f;
            else if (roll < 0.14f)
                plant = Plant::RugosaRose, scale = rng.range(0.7f, 1.1f), gap = 1.2f;
            break;
        case CoastZone::Marsh:
            // Cordgrass meadow, solid over the low marsh, broken toward its edge.
            if (roll < 0.45f + 0.45f * std::clamp((c.marsh - 0.35f) / 0.4f, 0.0f, 1.0f))
                plant = Plant::Cordgrass, scale = rng.range(0.85f, 1.2f), gap = 1.5f;
            break;
        case CoastZone::KeyUpland:
            if (roll < 0.035f)
                plant = Plant::SeaGrape, scale = rng.range(0.8f, 1.4f), gap = 1.6f;
            break;
        default: break;
        }
        if (plant == Plant::Count)
            continue;
        bool blocked = false;
        for (const TreeSpot& t : trees)
            if (std::abs(t.base.x - p.x) < 1.2f && std::abs(t.base.z - p.y) < 1.2f &&
                glm::length(glm::vec2(t.base.x, t.base.z) - p) < t.trunkRadius + gap) {
                blocked = true;
                break;
            }
        if (!blocked)
            add(plant, p, h, scale, yaw);
    }
}

void UndergrowthField::setSeason(Season season)
{
    if (season != m_season) {
        m_season = season;
        m_built = false;
    }
}

void UndergrowthField::buildLibrary()
{
    for (int k = 0; k < kPlants; ++k)
        for (int v = 0; v < kPlantVariants; ++v) {
            auto& slot = m_plants[size_t(k * kPlantVariants + v)];
            slot.reset();
            if (Plant(k) == Plant::Sapling)
                continue;
            const MeshData d = buildPlant(Plant(k), v, m_season);
            if (!d.indices.empty())
                slot = std::shared_ptr<redline::Mesh>(new redline::Mesh(d));
        }
    for (int v = 0; v < kPlantVariants; ++v) {
        const MeshData d = buildPlant(Plant::Litter, v, m_season, true);
        m_needles[size_t(v)] = d.indices.empty() ? nullptr : std::shared_ptr<redline::Mesh>(new redline::Mesh(d));
    }
    for (int s = 0; s < kSpecies; ++s) {
        const MeshData d = buildTree(Species(s), 1, 1, m_season); // a young one: the light tree, scaled down
        m_saplings[size_t(s)] = d.indices.empty() ? nullptr : std::shared_ptr<redline::Mesh>(new redline::Mesh(d));
    }
    m_built = true;
}

const redline::Mesh* UndergrowthField::mesh(const PlantSpot& s) const
{
    switch (s.plant) {
    case Plant::Sapling: return m_saplings[size_t(s.species)].get();
    case Plant::Litter:
        if (isConifer(s.species))
            return m_needles[s.variant].get();
        break;
    default: break;
    }
    return m_plants[size_t(int(s.plant) * kPlantVariants + s.variant)].get();
}

void UndergrowthField::update(const World& world, const glm::vec3& view, int budget)
{
    if (!m_built)
        buildLibrary();
    const glm::vec2 v(view.x, view.z);
    const float reach = kRange + 10.0f;
    const float pitch = world.pitch();
    const int last = world.blocksPerSide() - 1;
    const int bx0 = std::max(world.blockX(v.x - reach), 0), bx1 = std::min(world.blockX(v.x + reach), last);
    const int bz0 = std::max(world.blockZ(v.y - reach), 0), bz1 = std::min(world.blockZ(v.y + reach), last);
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz);
            const float d = blockDistance(lo, lo + glm::vec2(pitch), v);
            if (d <= reach && !m_blocks.count(key(bx, bz)))
                missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    int work = 0;
    for (const auto& m : missing) {
        if (work++ >= budget)
            break;
        const BlockPlan plan = world.planBlock(m.second.first, m.second.second);
        Block b;
        b.lo = {plan.x0, plan.z0};
        b.hi = {plan.x1, plan.z1};
        undergrowthSpots(world, plan, b.spots);
        m_blocks.emplace(key(m.second.first, m.second.second), std::move(b));
    }
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        if (blockDistance(it->second.lo, it->second.hi, v) > reach + 120.0f)
            it = m_blocks.erase(it);
        else
            ++it;
    }
}

void UndergrowthField::draw(const glm::vec3& view, std::vector<redline::MeshInstance>& instances, float time,
                            const glm::vec3* forcedWind) const
{
    m_stats = {};
    m_stats.blocks = m_blocks.size();
    if (!m_built)
        return;
    const glm::vec2 v(view.x, view.z);
    for (const auto& [k, b] : m_blocks) {
        m_stats.plants += b.spots.size();
        if (b.spots.empty() || blockDistance(b.lo, b.hi, v) > kRange)
            continue;
        const glm::vec2 c = (b.lo + b.hi) * 0.5f;
        const glm::vec3 wind = localWindAt({c.x, b.spots.front().base.y + 1.0f, c.y}, time, forcedWind);
        const glm::vec4 params(wind.x, wind.z, wind.y, 1024.0f);
        // Clipped hedges and tight shrubs barely stir; ivy is fixed to its wall.
        const glm::vec4 stiff(wind.x * 0.25f, wind.z * 0.25f, wind.y * 0.25f, 1024.0f);
        const glm::vec4 still(wind.x * 0.04f, wind.z * 0.04f, wind.y * 0.04f, 1024.0f);
        for (const PlantSpot& s : b.spots) {
            const float d = glm::length(glm::vec2(s.base.x, s.base.z) - v);
            // Small things go first: litter, tufts and crack weeds by 45-60 m, the rest by kRange.
            const float range = s.plant == Plant::CrackWeed                                       ? 45.0f
                                : s.plant == Plant::Litter || s.plant == Plant::Tuft             ? 60.0f
                                : s.plant == Plant::Flowers || s.plant == Plant::Perennial       ? 70.0f
                                : s.plant == Plant::DuneGrass || s.plant == Plant::Cordgrass     ? 80.0f
                                : s.plant == Plant::Forb || s.plant == Plant::WaterLily          ? 65.0f
                                : s.plant == Plant::Bluestem || s.plant == Plant::Switchgrass    ? 85.0f
                                                                                                 : kRange;
            if (d > range)
                continue;
            const redline::Mesh* m = mesh(s);
            if (!m)
                continue;
            const glm::vec4& sway = s.plant == Plant::Ivy || s.plant == Plant::WaterLily        ? still
                                    : s.plant == Plant::Hedge || s.plant == Plant::Foundation ? stiff
                                                                                              : params;
            redline::MeshInstance mi{m, plantFrame(s), s.base, sway};
            const float band = std::min(kFadeBand, range * 0.4f);
            if (d > range - band)
                mi.fade = -std::clamp((d - (range - band)) / band, 0.0f, 0.999f); // thinning out
            instances.push_back(mi);
            ++m_stats.drawn;
        }
    }
}

} // namespace sandbox::trees
