#include "Surfaces.h"
#include "OneOffCars.h"
#include "interiors/Wear.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include "weather/SnowTracks.h"
#include "Grass.h"
#include "trees/Crops.h"
#include "trees/Meadows.h"
#include "Foliage.h"
#include "Decals.h"
#include "destruction/BlastMarks.h"

namespace sandbox {

namespace {
Surfaces g_surfaces;

int add(redline::TextureLibrary& lib, const char* name, float tileMetres, glm::vec3 flat, float flatRough = 0.85f,
        float normalStrength = 1.0f)
{
    redline::TextureLayerDesc d;
    d.name = name;
    const std::string dir = std::string("textures/") + name + "/" + name;
    d.albedo = redline::assetPath(dir + "_diff.jpg");
    d.normal = redline::assetPath(dir + "_nor_gl.jpg");
    d.arm = redline::assetPath(dir + "_arm.jpg");
    d.tileMetres = tileMetres;
    d.flatColor = flat;
    d.flatRoughness = flatRough;
    d.normalStrength = normalStrength;
    return lib.add(d);
}
// Polished concrete, made here: soft drifting clouds of lighter and darker grey (a floor ground
// and sealed, no aggregate showing), a faint fine grain, and a low, uneven roughness so it keeps a
// soft sheen. Tileable: every wave fits the sheet a whole number of times.
redline::TextureLayerDesc polishedConcrete()
{
    constexpr int N = 256;
    auto albedo = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    auto arm = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    auto normal = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    const float tau = 6.2831853f;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float u = float(x) / N, v = float(y) / N;
            const float clouds = 0.5f * std::sin(tau * (u * 1.0f + 0.3f * std::sin(tau * v * 2.0f))) * std::sin(tau * (v * 1.0f + 0.2f))
                                 + 0.3f * std::sin(tau * (u * 3.0f + v * 2.0f) + 1.7f * std::sin(tau * u * 2.0f))
                                 + 0.2f * std::sin(tau * (v * 5.0f - u * 3.0f) + std::sin(tau * v * 3.0f));
            const uint32_t h = (uint32_t(x) * 73856093u) ^ (uint32_t(y) * 19349663u);
            const float grain = float((h * 2654435761u) >> 24) / 255.0f - 0.5f;
            const float g = std::clamp(150.0f + 13.0f * clouds + 4.0f * grain, 0.0f, 255.0f);
            uint8_t* a = &(*albedo)[(size_t(y) * N + x) * 4];
            a[0] = uint8_t(g); a[1] = uint8_t(g); a[2] = uint8_t(std::min(255.0f, g + 3.0f)); a[3] = 255;
            uint8_t* r = &(*arm)[(size_t(y) * N + x) * 4];
            r[0] = 255; r[1] = uint8_t(std::clamp(38.0f + 16.0f * clouds, 18.0f, 70.0f)); r[2] = 0; r[3] = 255;
            uint8_t* n = &(*normal)[(size_t(y) * N + x) * 4];
            n[0] = 128; n[1] = 128; n[2] = 255; n[3] = 255;
        }
    redline::TextureLayerDesc d;
    d.name = "polished_concrete";
    d.albedoPixels = albedo;
    d.armPixels = arm;
    d.normalPixels = normal;
    d.pixelsWidth = N;
    d.pixelsHeight = N;
    d.tileMetres = 7.0f;
    d.flatColor = glm::vec3(0.58f);
    d.flatRoughness = 0.3f;
    return d;
}
// A texture made here, pixel by pixel: f(u, v, h) gives albedo RGB (0-255), roughness (0-255)
// and a bump height (for the normal map); u, v run 0..1 over the sheet.
struct TexelOut {
    float r, g, b, rough, bump;
};
template <class F>
redline::TextureLayerDesc madeTexture(const char* name, int N, float tileMetres, glm::vec3 flat, float flatRough, F f)
{
    auto albedo = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    auto arm = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    auto normal = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    std::vector<float> bump(size_t(N) * N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const uint32_t h = ((uint32_t(x) * 73856093u) ^ (uint32_t(y) * 19349663u)) * 2654435761u;
            const TexelOut t = f(float(x) / N, float(y) / N, float(h >> 8) / 16777216.0f);
            uint8_t* a = &(*albedo)[(size_t(y) * N + x) * 4];
            a[0] = uint8_t(std::clamp(t.r, 0.0f, 255.0f));
            a[1] = uint8_t(std::clamp(t.g, 0.0f, 255.0f));
            a[2] = uint8_t(std::clamp(t.b, 0.0f, 255.0f));
            a[3] = 255;
            uint8_t* r = &(*arm)[(size_t(y) * N + x) * 4];
            r[0] = 255; r[1] = uint8_t(std::clamp(t.rough, 0.0f, 255.0f)); r[2] = 0; r[3] = 255;
            bump[size_t(y) * N + x] = t.bump;
        }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float dx = bump[size_t(y) * N + (x + 1) % N] - bump[size_t(y) * N + (x + N - 1) % N];
            const float dy = bump[size_t((y + 1) % N) * N + x] - bump[size_t((y + N - 1) % N) * N + x];
            glm::vec3 n = glm::normalize(glm::vec3(-dx * 2.0f, -dy * 2.0f, 1.0f));
            uint8_t* o = &(*normal)[(size_t(y) * N + x) * 4];
            o[0] = uint8_t(128 + 127 * n.x); o[1] = uint8_t(128 + 127 * n.y); o[2] = uint8_t(128 + 127 * n.z); o[3] = 255;
        }
    redline::TextureLayerDesc d;
    d.name = name;
    d.albedoPixels = albedo;
    d.armPixels = arm;
    d.normalPixels = normal;
    d.pixelsWidth = N;
    d.pixelsHeight = N;
    d.tileMetres = tileMetres;
    d.flatColor = flat;
    d.flatRoughness = flatRough;
    return d;
}

float wave(float u, float v, float a, float b, float ph) { return std::sin(6.2831853f * (u * a + v * b) + ph); }

// Vein-cut travertine (the stone cut across its beds): level bands of cream, honey and grey
// that wander a little, long thin pits running along them (polished but unfilled), a high
// polish. Bands run along u (so across a wall when u is along it, v up).
redline::TextureLayerDesc travertineTexture()
{
    return madeTexture("travertine_vein", 512, 2.4f, {0.84f, 0.8f, 0.72f}, 0.25f, [](float u, float v, float h) {
        // The bedding: soft level bands that wander (not ruled lines), unevenly spaced, a few
        // darker seams, and the open pores travertine is known for strung out along them.
        const float drift = 0.03f * wave(u, 0, 1, 0, 0.3f) + 0.012f * wave(u, v, 3, 1, 1.1f) + 0.004f * wave(u, v, 9, 4, 2.0f);
        const float w = v + drift;
        const float bands = 0.5f * wave(0, w, 0, 5, 0.0f) * (0.6f + 0.4f * wave(u, 0, 2, 0, 0.9f)) + 0.3f * wave(u * 0.2f, w, 1, 13, 1.3f);
        const float seamField = wave(u * 0.3f, w, 1, 17, 0.4f) * wave(0, w, 0, 3, 2.1f);
        const float seam = seamField > 0.6f ? (seamField - 0.6f) / 0.4f : 0.0f; // soft, wide, faint
        // pores: sparse little lens shapes, longer across than up, mostly in the darker bands
        const float porePlace = wave(u, w, 37, 3, 0.7f) * wave(u, w, 5, 113, 0.2f);
        const bool pore = porePlace > 0.93f && bands < 0.0f && h > 0.5f;
        const float tone = 222.0f + 9.0f * bands - 9.0f * seam * seam + 4.0f * (h - 0.5f);
        TexelOut t;
        t.r = tone;
        t.g = tone * 0.955f;
        t.b = tone * 0.87f - 2.0f * seam;
        if (pore) {
            t.r *= 0.9f; t.g *= 0.88f; t.b *= 0.85f;
        }
        t.rough = pore ? 150.0f : 44.0f + 10.0f * h;
        t.bump = pore ? -1.0f : 0.0f;
        return t;
    });
}

// Polished white marble (a grey-veined white, as in the lobby's 1995 floor): milky white with
// soft grey clouds and a few long, faint veins drifting diagonally, a high polish.
redline::TextureLayerDesc marbleWhiteTexture()
{
    return madeTexture("marble_white", 512, 2.4f, {0.86f, 0.86f, 0.85f}, 0.12f, [](float u, float v, float h) {
        const float warpU = u + 0.05f * wave(u, v, 1, 2, 0.3f) + 0.02f * wave(u, v, 3, -2, 1.7f);
        const float warpV = v + 0.05f * wave(u, v, 2, -1, 2.2f) + 0.02f * wave(u, v, -3, 4, 0.9f);
        const float cloud = 0.5f * wave(warpU, warpV, 2, 1, 0.0f) + 0.3f * wave(warpU, warpV, -3, 5, 1.2f) + 0.2f * wave(warpU, warpV, 7, 3, 0.4f);
        // veins: where a slow diagonal field crosses zero, a soft grey line, broken up
        const float field = wave(warpU, warpV, 1, 1, 0.5f) + 0.35f * wave(warpU, warpV, 4, 3, 2.0f);
        const float vein = std::max(0.0f, 1.0f - std::abs(field) / 0.14f) * (0.6f + 0.4f * wave(warpU, warpV, 2, -3, 1.0f));
        const float tone = 232.0f + 7.0f * cloud - 20.0f * vein * vein + 3.0f * (h - 0.5f);
        TexelOut t{tone * 0.985f, tone * 0.99f, tone, 22.0f + 6.0f * h, 0.0f};
        return t;
    });
}

// Polished black granite (an absolute black with flecks): near black, a scatter of grey and a
// few white feldspar specks and mica glints, a mirror polish.
redline::TextureLayerDesc graniteTexture()
{
    return madeTexture("granite_black", 512, 1.2f, {0.06f, 0.06f, 0.065f}, 0.15f, [](float u, float v, float h) {
        const float cloud = 0.5f * wave(u, v, 3, 2, 0.4f) + 0.5f * wave(u, v, -2, 5, 1.3f);
        float g = 22.0f + 5.0f * cloud;
        if (h > 0.985f)
            g = 150.0f + 60.0f * (h - 0.985f) / 0.015f; // white specks
        else if (h > 0.93f)
            g = 52.0f + 20.0f * h; // grey grains
        TexelOut t{g, g, g * 1.04f, 24.0f + 10.0f * h, 0.0f};
        return t;
    });
}

} // namespace

void registerSurfaces(redline::TextureLibrary& lib)
{
    Surfaces& s = g_surfaces;
    // Sizes: how many metres one repeat of each photo covers, measured off
    // the photos (a brick course is 7.5 cm, a sidewalk slab ~1.5 m).
    s.asphalt = add(lib, "asphalt_02", 4.0f, {0.22f, 0.22f, 0.23f});
    s.sidewalk = add(lib, "concrete_pavement", 3.0f, {0.62f, 0.61f, 0.58f});
    s.concrete = add(lib, "brushed_concrete", 2.5f, {0.6f, 0.6f, 0.58f});
    s.brickRed = add(lib, "red_brick_03", 1.3f, {0.55f, 0.3f, 0.24f});
    s.brickDark = add(lib, "brick_wall_10", 2.1f, {0.35f, 0.22f, 0.19f});
    s.brickFactory = add(lib, "factory_brick", 1.45f, {0.6f, 0.42f, 0.32f});
    s.brickYellow = add(lib, "yellow_brick", 2.1f, {0.7f, 0.58f, 0.4f});
    s.limestone = add(lib, "large_sandstone_blocks", 3.5f, {0.72f, 0.68f, 0.58f});
    s.ashlar = add(lib, "sandstone_blocks_05", 2.2f, {0.74f, 0.7f, 0.62f}); // cut blocks, five courses of 0.44 m
    s.plaster = add(lib, "white_plaster_02", 3.0f, {0.85f, 0.84f, 0.8f});
    s.concreteWall = add(lib, "concrete_wall_004", 2.4f, {0.6f, 0.6f, 0.56f});
    s.roofGravel = add(lib, "tarred_gravel", 3.0f, {0.3f, 0.3f, 0.31f});
    s.grass = add(lib, "leafy_grass", 2.5f, {0.3f, 0.45f, 0.2f});
    s.floorTiles = add(lib, "floor_tiles_06", 1.2f, {0.6f, 0.6f, 0.6f}, 0.4f);
    s.linoleum = add(lib, "linoleum_brown", 2.0f, {0.5f, 0.4f, 0.3f}, 0.5f);
    s.ceiling = add(lib, "ceiling_interior", 2.0f, {0.85f, 0.85f, 0.83f});
    s.wood = add(lib, "dark_wood", 1.5f, {0.35f, 0.22f, 0.14f}, 0.5f);
    s.marble = add(lib, "marble_tiles", 2.0f, {0.8f, 0.8f, 0.78f}, 0.3f);
    s.shutter = add(lib, "painted_metal_shutter", 2.0f, {0.5f, 0.5f, 0.5f}, 0.5f);
    s.metal = add(lib, "metal_plate", 1.5f, {0.45f, 0.45f, 0.47f}, 0.5f);
    s.denim = add(lib, "denim_fabric", 0.35f, {0.2f, 0.27f, 0.4f}, 0.9f, 0.8f);
    s.cotton = add(lib, "cotton_jersey", 0.25f, {0.85f, 0.85f, 0.83f}, 0.9f, 0.6f);
    s.leather = add(lib, "brown_leather", 0.6f, {0.25f, 0.17f, 0.12f}, 0.5f);
    s.sand = add(lib, "coast_sand_01", 3.0f, {0.62f, 0.55f, 0.42f});
    s.rock = add(lib, "aerial_rocks_02", 9.0f, {0.3f, 0.29f, 0.27f});
    s.soil = add(lib, "aerial_mud_1", 7.0f, {0.13f, 0.095f, 0.07f});
    s.riverbank = add(lib, "brown_mud_rocks_01", 2.6f, {0.2f, 0.18f, 0.15f});
    s.mud = add(lib, "brown_mud_03", 2.2f, {0.1f, 0.08f, 0.06f});
    // Shy Town in 1871 (a past year, ShyTown.h): clapboard (boards ~15 cm to the weather), plank sidewalks, dirt streets.
    s.clapboard = add(lib, "weathered_plank_siding", 2.0f, {0.52f, 0.47f, 0.4f});
    s.planks = add(lib, "weathered_planks", 2.0f, {0.4f, 0.33f, 0.25f});
    s.dirtRoad = add(lib, "brown_mud_03", 3.0f, {0.3f, 0.26f, 0.21f}); // trodden by hooves and wheels, dark where wet
    s.setts = add(lib, "cobblestone_pavement", 1.6f, {0.35f, 0.33f, 0.31f});
    s.bark = add(lib, "bark_brown_02", 1.6f, {0.3f, 0.25f, 0.2f}, 0.9f, 1.4f);
    s.pineBark = add(lib, "pine_bark", 1.4f, {0.32f, 0.24f, 0.18f}, 0.9f, 1.4f);
    s.polished = lib.add(polishedConcrete());
    s.travertine = lib.add(travertineTexture());     // vein-cut, polished: the Sentinel's 1973 stone
    s.marbleWhite = lib.add(marbleWhiteTexture());   // grey-veined white, polished: lobby floors
    s.graniteBlack = lib.add(graniteTexture());      // absolute black with flecks: desk tops, bases
    s.oak = add(lib, "wood_floor", 2.0f, {0.55f, 0.4f, 0.26f}, 0.45f); // the same set the places register (shared by name)
    s.leaves = lib.add(leafAtlas());
    s.blossoms = lib.add(blossomAtlas());
    s.grassCards = lib.add(grassAtlas());
    s.cropCards = lib.add(trees::cropAtlas());
    trees::setCropAtlasLayer(s.cropCards);
    s.meadowCards = lib.add(trees::meadowAtlas());
    trees::setMeadowAtlasLayer(s.meadowCards);
    s.decals = lib.add(decalAtlas());
    s.interiorWear = lib.add(interiors::wearAtlas()); // damp, cracks, leaks, soot (interiors/Wear.h)
    s.snowTracks = lib.add(weather::snowTrackAtlas());
    {
        // The prints in mud and sand: the colours of brown_mud_03 and coast_sand_01
        // (their average, linear), wet and dark in the bottom of a print.
        weather::TrackPalette mud;
        mud.name = "mud_tracks";
        mud.ground = {0.16f, 0.125f, 0.085f};
        mud.pressed = {0.1f, 0.076f, 0.05f};
        mud.rim = {0.2f, 0.158f, 0.108f};
        mud.roughGround = 0.8f;
        mud.roughPressed = 0.25f; // water lying in the bottom
        mud.pressedShare = 0.7f;
        mud.coverInside = 0.6f;   // the bank's own grit shows through
        mud.normalStrength = 2.4f;
        s.mudTracks = lib.add(weather::trackAtlas(mud));
        weather::TrackPalette sand;
        sand.name = "sand_tracks";
        sand.ground = {0.235f, 0.18f, 0.112f};
        sand.pressed = {0.15f, 0.112f, 0.07f};
        sand.rim = {0.3f, 0.235f, 0.15f};
        sand.roughGround = 0.92f;
        sand.roughPressed = 0.85f;
        sand.pressedShare = 0.75f;
        sand.normalStrength = 2.6f;
        s.sandTracks = lib.add(weather::trackAtlas(sand));
    }
    s.blastMarks = lib.add(destruction::blastMarksAtlas());
    {
        // Weathering masks (look step 10), kept in the repository rather than
        // downloaded: R rain streaks, G stains, B grit. Only the ARM slot is read.
        redline::TextureLayerDesc d;
        d.name = "grime_masks";
        d.arm = redline::assetPath("textures/grime/grime_masks.png");
        d.flatColor = glm::vec3(0.5f);
        s.grime = lib.add(d);
    }
    auto picture = [&](const char* name, const char* file) {
        redline::TextureLayerDesc d;
        d.name = name;
        d.albedo = redline::assetPath(std::string("textures/sentinel/") + file);
        d.tileMetres = 1.0f; // model-style UVs: 0..1 over the sheet
        d.flatColor = glm::vec3(0.45f, 0.55f, 0.7f);
        d.flatRoughness = 0.35f;
        return lib.add(d);
    };
    s.sentinelPrints = picture("sentinel_prints", "prints.jpg");
    s.sentinelPanorama = picture("sentinel_panorama", "panorama.jpg");
    s.sentinelLetters = picture("sentinel_letters", "letters.jpg");
    s.sentinelSky = picture("sentinel_sky", "sky.jpg");
    s.sentinelDown = picture("sentinel_down", "down.jpg");
    s.sentinelLounge = picture("sentinel_lounge", "lounge.jpg");
    // Car trim: tile sizes are about the scans' own (Poly Haven's measured sizes); the two leathers a little
    // larger, so their grain still reads from the open door (round 6). Colour comes from the car (the
    // shaders keep only each scan's light and dark), so the flat stand-ins are a mid grey.
    s.carTrim[int(CarTrim::Leather)] = add(lib, "leather_white", 0.42f, {0.5f, 0.5f, 0.5f}, 0.45f, 1.5f);
    s.carTrim[int(CarTrim::WornLeather)] = add(lib, "fabric_leather_02", 0.65f, {0.5f, 0.5f, 0.5f}, 0.5f, 1.2f);
    s.carTrim[int(CarTrim::Suede)] = add(lib, "scuba_suede", 0.28f, {0.5f, 0.5f, 0.5f}, 0.9f, 0.7f);
    s.carTrim[int(CarTrim::Carpet)] = add(lib, "dirty_carpet", 0.60f, {0.5f, 0.5f, 0.5f}, 0.95f, 1.1f);
    s.carTrim[int(CarTrim::Vinyl)] = add(lib, "leather_red_03", 0.30f, {0.5f, 0.5f, 0.5f}, 0.4f);
    s.carTrim[int(CarTrim::Cloth)] = add(lib, "poly_wool_herringbone", 0.27f, {0.5f, 0.5f, 0.5f}, 0.9f, 0.9f);
    setCarTrimLayers(s.carTrim);
}

const Surfaces& surfaces() { return g_surfaces; }

bool unpavedIn(int year) { return year != 0 && year < 1880; }
int roadSurface(int year) { return unpavedIn(year) ? g_surfaces.dirtRoad : g_surfaces.asphalt; }
int sidewalkSurface(int year) { return unpavedIn(year) ? g_surfaces.planks : g_surfaces.sidewalk; }

} // namespace sandbox
