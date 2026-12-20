#include "Surfaces.h"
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
    s.bark = add(lib, "bark_brown_02", 1.6f, {0.3f, 0.25f, 0.2f}, 0.9f, 1.4f);
    s.pineBark = add(lib, "pine_bark", 1.4f, {0.32f, 0.24f, 0.18f}, 0.9f, 1.4f);
    s.leaves = lib.add(leafAtlas());
    s.grassCards = lib.add(grassAtlas());
    s.cropCards = lib.add(trees::cropAtlas());
    trees::setCropAtlasLayer(s.cropCards);
    s.meadowCards = lib.add(trees::meadowAtlas());
    trees::setMeadowAtlasLayer(s.meadowCards);
    s.decals = lib.add(decalAtlas());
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
}

const Surfaces& surfaces() { return g_surfaces; }

} // namespace sandbox
