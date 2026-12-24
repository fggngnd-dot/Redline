#include "Surfaces.h"
#include "weather/SnowTracks.h"
#include "Grass.h"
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
    // Shy Town in 1871 (a past year, ShyTown.h): clapboard (boards ~15 cm to the weather), plank sidewalks, dirt streets.
    s.clapboard = add(lib, "weathered_plank_siding", 2.0f, {0.52f, 0.47f, 0.4f});
    s.planks = add(lib, "weathered_planks", 2.0f, {0.4f, 0.33f, 0.25f});
    s.dirtRoad = add(lib, "brown_mud_03", 3.0f, {0.3f, 0.26f, 0.21f}); // trodden by hooves and wheels, dark where wet
    s.setts = add(lib, "cobblestone_pavement", 1.6f, {0.35f, 0.33f, 0.31f});
    s.bark = add(lib, "bark_brown_02", 1.6f, {0.3f, 0.25f, 0.2f}, 0.9f, 1.4f);
    s.pineBark = add(lib, "pine_bark", 1.4f, {0.32f, 0.24f, 0.18f}, 0.9f, 1.4f);
    s.leaves = lib.add(leafAtlas());
    s.blossoms = lib.add(blossomAtlas());
    s.grassCards = lib.add(grassAtlas());
    s.decals = lib.add(decalAtlas());
    s.snowTracks = lib.add(weather::snowTrackAtlas());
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

bool unpavedIn(int year) { return year != 0 && year < 1880; }
int roadSurface(int year) { return unpavedIn(year) ? g_surfaces.dirtRoad : g_surfaces.asphalt; }
int sidewalkSurface(int year) { return unpavedIn(year) ? g_surfaces.planks : g_surfaces.sidewalk; }

} // namespace sandbox
