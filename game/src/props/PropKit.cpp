#include "props/PropKit.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Image.h>
#include <redline/Model.h>
#include <string>

namespace sandbox::props {

namespace {
// Sizes from the models (footprint x, height, footprint z), rounded up a little.
const KitPropInfo kInfo[] = {
    {"rtu_small", "roof", 240.0f, 90.0f, {2.1f, 1.45f, 1.35f}, true},
    {"rtu_medium", "roof", 250.0f, 100.0f, {2.95f, 1.7f, 1.8f}, true},
    {"rtu_large", "roof", 260.0f, 110.0f, {4.5f, 2.0f, 2.3f}, true},
    {"condenser", "roof", 200.0f, 70.0f, {1.0f, 1.0f, 1.0f}, true},
    {"exhaust_fan", "roof", 220.0f, 70.0f, {0.95f, 1.05f, 0.95f}, true},
    {"mushroom_vent", "roof", 220.0f, 55.0f, {0.75f, 0.75f, 0.75f}, true},
    {"turbine_vent", "roof", 200.0f, 50.0f, {0.55f, 0.7f, 0.55f}, false},
    {"vent_stacks", "roof", 160.0f, 45.0f, {0.9f, 0.6f, 0.9f}, false},
    {"roof_hatch", "roof", 220.0f, 55.0f, {1.05f, 0.4f, 1.15f}, true},
    {"skylight", "roof", 220.0f, 60.0f, {1.4f, 0.55f, 1.4f}, true},
    {"satellite_dish", "roof", 220.0f, 55.0f, {1.0f, 1.4f, 1.0f}, false},
    {"aerial", "roof", 220.0f, 70.0f, {0.3f, 3.2f, 0.3f}, false},
    {"pipe_run", "roof", 160.0f, 50.0f, {6.0f, 0.2f, 0.45f}, false},
    {"wall_pack", "lights", 150.0f, 40.0f, {0.36f, 0.26f, 0.22f}, false, true},
    {"gooseneck", "lights", 150.0f, 40.0f, {0.37f, 0.27f, 0.8f}, false, true},
    {"bulkhead", "lights", 110.0f, 30.0f, {0.3f, 0.2f, 0.14f}, false, true},
    {"jelly_jar", "lights", 110.0f, 30.0f, {0.12f, 0.8f, 0.09f}, false, true},
    {"sconce", "lights", 130.0f, 35.0f, {0.17f, 0.33f, 0.26f}, false, true},
    {"floodlight", "lights", 170.0f, 45.0f, {0.68f, 0.21f, 0.29f}, false, true},
    {"garbage_cart", "bins", 120.0f, 35.0f, {0.68f, 1.1f, 0.88f}, true},
    {"recycling_cart", "bins", 120.0f, 35.0f, {0.68f, 1.1f, 0.88f}, true},
    {"roll_off", "bins", 220.0f, 70.0f, {7.4f, 1.75f, 2.6f}, true},
    {"shopping_cart", "bins", 90.0f, 30.0f, {0.66f, 1.05f, 1.0f}, false},
    {"sofa", "bins", 110.0f, 35.0f, {2.05f, 0.9f, 0.95f}, true},
    {"mattress", "bins", 110.0f, 35.0f, {1.56f, 2.0f, 0.65f}, false},
    {"box_pile", "bins", 90.0f, 30.0f, {1.1f, 1.15f, 0.9f}, false},
    {"bag_pile", "bins", 90.0f, 30.0f, {2.2f, 0.8f, 1.3f}, false},
    {"tyre_stack", "bins", 110.0f, 35.0f, {1.5f, 1.0f, 1.3f}, true},
    {"vending_soda", "street", 140.0f, 40.0f, {0.98f, 1.84f, 0.85f}, true},
    {"vending_snack", "street", 140.0f, 40.0f, {0.98f, 1.84f, 0.88f}, true},
    {"ice_chest", "street", 130.0f, 40.0f, {1.54f, 1.26f, 0.8f}, true},
    {"propane_cage", "street", 130.0f, 40.0f, {1.34f, 1.52f, 0.86f}, true},
    {"sandwich_board", "street", 80.0f, 25.0f, {0.62f, 1.0f, 0.52f}, false},
    {"cafe_set", "street", 90.0f, 30.0f, {1.55f, 0.92f, 0.7f}, false},
    {"planter", "street", 110.0f, 35.0f, {1.28f, 1.05f, 0.7f}, true},
    {"donation_bin", "street", 130.0f, 40.0f, {1.26f, 1.95f, 1.36f}, true},
    {"pallet_jack", "industry", 80.0f, 25.0f, {0.56f, 1.36f, 1.48f}, false},
    {"ibc_tote", "industry", 120.0f, 35.0f, {1.2f, 1.16f, 1.0f}, true},
    {"cable_reel", "industry", 110.0f, 35.0f, {0.8f, 1.2f, 1.2f}, true},
    {"propane_rack", "industry", 110.0f, 35.0f, {1.04f, 1.47f, 0.68f}, true},
    {"pallet_load", "industry", 120.0f, 35.0f, {1.22f, 1.34f, 1.02f}, true},
    {"pallet_stack", "industry", 110.0f, 35.0f, {1.3f, 1.26f, 1.1f}, true},
    {"stillage", "industry", 100.0f, 30.0f, {1.24f, 1.03f, 1.04f}, true},
    {"spill_pallet", "industry", 110.0f, 35.0f, {1.3f, 1.22f, 0.68f}, true},
    {"round_bale", "farm", 160.0f, 45.0f, {1.2f, 1.5f, 1.5f}, true},
    {"square_bales", "farm", 120.0f, 35.0f, {1.4f, 1.1f, 1.4f}, true},
    {"grain_bin", "farm", 400.0f, 90.0f, {8.7f, 9.7f, 9.4f}, true},
    {"stave_silo", "farm", 400.0f, 90.0f, {5.6f, 18.0f, 6.6f}, true},
    {"stock_tank", "farm", 110.0f, 35.0f, {2.4f, 0.62f, 1.2f}, true},
    {"bale_feeder", "farm", 130.0f, 40.0f, {2.5f, 1.3f, 2.5f}, true},
    {"fuel_tank", "farm", 140.0f, 40.0f, {2.1f, 2.95f, 1.4f}, true},
    {"propane_tank", "farm", 150.0f, 45.0f, {3.0f, 1.35f, 1.0f}, true},
};

// Lenses and lights, from the models (glTF axes: x along the wall, y up, z out of it).
const KitGlow kGlows[] = {
    // wall pack: a prismatic lens facing down and out, cool white 4000 K, a wide throw down the wall
    {{0.0f, -0.035f, 0.19f}, {0.14f, 0.06f, 0.025f}, 0.0f, {0.32f, 0.31f, 0.29f}, {0.0f, -0.12f, 0.3f}, {0.0f, -0.75f, 0.66f}, -0.25f, 15.0f, {1.0f, 0.95f, 0.86f}},
    // gooseneck: the bulb under its shade, warm, straight down onto the sign and the pavement
    {{0.0f, -0.045f, 0.62f}, {0.15f, 0.008f, 0.15f}, 0.0f, {0.34f, 0.29f, 0.2f}, {0.0f, -0.12f, 0.64f}, {0.0f, -0.97f, 0.24f}, 0.35f, 9.0f, {1.0f, 0.82f, 0.58f}},
    // bulkhead: an opal lens, warm
    {{0.0f, 0.0f, 0.085f}, {0.12f, 0.075f, 0.03f}, 0.0f, {0.33f, 0.29f, 0.22f}, {0.0f, 0.0f, 0.3f}, {0.0f, -0.4f, 0.9f}, -2.0f, 7.0f, {1.0f, 0.8f, 0.55f}},
    // jelly jar: a clear jar round a bare warm bulb
    {{0.0f, -0.14f, 0.06f}, {0.045f, 0.065f, 0.045f}, 0.0f, {0.36f, 0.3f, 0.2f}, {0.0f, -0.2f, 0.2f}, {0.0f, -1.0f, 0.0f}, -2.0f, 7.0f, {1.0f, 0.78f, 0.5f}},
    // sconce: amber glass panes, a soft glow by the door
    {{0.0f, -0.04f, 0.18f}, {0.062f, 0.098f, 0.062f}, 0.0f, {0.38f, 0.29f, 0.16f}, {0.0f, -0.04f, 0.3f}, {0.0f, -0.3f, 0.95f}, -2.0f, 5.0f, {1.0f, 0.74f, 0.45f}},
    // twin floods: two lenses tipped down, bright cool white over a yard
    {{0.22f, -0.04f, 0.245f}, {0.1f, 0.06f, 0.03f}, 1.0f, {0.33f, 0.33f, 0.31f}, {0.0f, -0.2f, 0.5f}, {0.0f, -0.6f, 0.8f}, 0.2f, 24.0f, {1.0f, 0.97f, 0.9f}},
    // cold-drink machine: the lit selection column (grounded model: y up from the pavement), a cool glow on the sidewalk
    {{0.33f, 1.27f, 0.42f}, {0.09f, 0.3f, 0.004f}, 0.0f, {0.3f, 0.31f, 0.32f}, {0.0f, 1.2f, 0.7f}, {0.0f, -0.55f, 0.83f}, -2.0f, 4.0f, {0.85f, 0.92f, 1.0f}},
    // snack machine: the strip light along the top of the window
    {{-0.13f, 1.69f, 0.36f}, {0.33f, 0.012f, 0.012f}, 0.0f, {0.33f, 0.33f, 0.32f}, {-0.13f, 1.3f, 0.7f}, {0.0f, -0.5f, 0.87f}, -2.0f, 4.0f, {0.9f, 0.95f, 1.0f}},
};
// Which glow each lit prop has (-1: none).
int glowIndex(KitProp id)
{
    if (id >= KitProp::WallPack && id <= KitProp::Floodlight)
        return int(id) - int(KitProp::WallPack);
    if (id == KitProp::VendingSoda)
        return 6;
    if (id == KitProp::VendingSnack)
        return 7;
    return -1;
}

// How bright each light is (its colour above is the tint).
const float kGlowPower[] = {9.0f, 7.0f, 4.0f, 4.0f, 3.0f, 18.0f, 2.0f, 2.0f};
static_assert(sizeof(kGlowPower) / sizeof(kGlowPower[0]) == sizeof(kGlows) / sizeof(kGlows[0]), "one power per glow");
static_assert(sizeof(kInfo) / sizeof(kInfo[0]) == size_t(KitProp::Count), "one entry per kit prop");

glm::vec3 standInColour(KitProp id)
{
    switch (id) {
    case KitProp::RtuSmall:
    case KitProp::RtuMedium:
    case KitProp::RtuLarge: return {0.42f, 0.42f, 0.4f};
    case KitProp::Condenser: return {0.32f, 0.32f, 0.31f};
    case KitProp::Skylight: return {0.7f, 0.72f, 0.72f};
    case KitProp::SatelliteDish: return {0.65f, 0.65f, 0.63f};
    case KitProp::PipeRun: return {0.5f, 0.4f, 0.1f};
    case KitProp::GarbageCart:
    case KitProp::BagPile:
    case KitProp::TyreStack: return {0.03f, 0.03f, 0.03f};
    case KitProp::RecyclingCart: return {0.04f, 0.12f, 0.35f};
    case KitProp::RollOff: return {0.3f, 0.12f, 0.05f};
    case KitProp::Sofa:
    case KitProp::BoxPile: return {0.3f, 0.22f, 0.13f};
    case KitProp::Mattress: return {0.6f, 0.58f, 0.53f};
    case KitProp::VendingSoda: return {0.5f, 0.04f, 0.04f};
    case KitProp::VendingSnack: return {0.06f, 0.06f, 0.07f};
    case KitProp::IceChest: return {0.75f, 0.77f, 0.8f};
    case KitProp::PropaneCage: return {0.12f, 0.2f, 0.4f};
    case KitProp::SandwichBoard: return {0.1f, 0.09f, 0.08f};
    case KitProp::CafeSet: return {0.25f, 0.2f, 0.15f};
    case KitProp::Planter: return {0.3f, 0.36f, 0.25f};
    case KitProp::DonationBin: return {0.1f, 0.3f, 0.15f};
    case KitProp::PalletJack: return {0.55f, 0.08f, 0.05f};
    case KitProp::IbcTote:
    case KitProp::PalletLoad: return {0.75f, 0.75f, 0.72f};
    case KitProp::CableReel:
    case KitProp::PalletStack: return {0.42f, 0.33f, 0.22f};
    case KitProp::PropaneRack:
    case KitProp::Stillage: return {0.45f, 0.46f, 0.45f};
    case KitProp::SpillPallet: return {0.8f, 0.62f, 0.05f};
    case KitProp::RoundBale:
    case KitProp::SquareBales:
    case KitProp::BaleFeeder: return {0.62f, 0.52f, 0.3f};
    case KitProp::GrainBin:
    case KitProp::StockTank: return {0.66f, 0.67f, 0.66f};
    case KitProp::StaveSilo: return {0.66f, 0.64f, 0.6f};
    case KitProp::FuelTank: return {0.55f, 0.08f, 0.05f};
    case KitProp::PropaneTank: return {0.85f, 0.85f, 0.83f};
    default: return {0.45f, 0.45f, 0.45f};
    }
}
} // namespace

const KitPropInfo& kitPropInfo(KitProp id)
{
    return kInfo[size_t(id)];
}

const KitGlow* kitPropGlow(KitProp id)
{
    static const auto table = [] {
        std::array<KitGlow, sizeof(kGlows) / sizeof(kGlows[0])> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            t[i] = kGlows[i];
            t[i].light *= kGlowPower[i];
        }
        return t;
    }();
    const int i = glowIndex(id);
    return i < 0 ? nullptr : &table[size_t(i)];
}

namespace {
// The lens, as a glowing box laid over the model's.
void addGlow(redline::MeshData& mesh, KitProp id)
{
    const KitGlow* g = kitPropGlow(id);
    if (!g)
        return;
    redline::MeshBuilder mb;
    mb.box(g->centre - g->half, g->centre + g->half, g->colour, redline::Material::Emissive);
    if (g->mirrorX != 0.0f) {
        const glm::vec3 c{-g->centre.x, g->centre.y, g->centre.z};
        mb.box(c - g->half, c + g->half, g->colour, redline::Material::Emissive);
    }
    mb.data().bounds = mesh.bounds;
    redline::MeshBuilder all;
    all.append(mesh, glm::mat3(1.0f), glm::vec3(0.0f));
    all.append(mb.data(), glm::mat3(1.0f), glm::vec3(0.0f));
    const redline::Bounds b = mesh.bounds;
    mesh = std::move(all.data());
    mesh.bounds = b;
}
} // namespace

redline::MeshData kitPropSimpleMesh(KitProp id)
{
    const KitPropInfo& info = kitPropInfo(id);
    redline::MeshBuilder mb;
    const glm::vec3 c = standInColour(id);
    const glm::vec3 h{info.size.x * 0.45f, 0.0f, info.size.z * 0.45f};
    if (info.wall) { // against the wall, round its mounting point
        mb.box({-h.x, -info.size.y * 0.4f, 0.0f}, {h.x, info.size.y * 0.4f, info.size.z * 0.9f}, glm::vec3(0.06f), redline::Material::Plain);
        redline::MeshData d = std::move(mb.data());
        addGlow(d, id);
        return d;
    }
    switch (id) {
    case KitProp::Aerial:
        mb.box({-0.03f, 0.0f, -0.03f}, {0.03f, info.size.y, 0.03f}, c, redline::Material::Plain);
        mb.box({-0.6f, info.size.y - 0.15f, -0.03f}, {0.6f, info.size.y - 0.1f, 0.03f}, c, redline::Material::Plain);
        break;
    case KitProp::PipeRun:
        mb.box({-3.0f, 0.08f, -0.12f}, {3.0f, 0.18f, 0.12f}, c, redline::Material::Plain);
        break;
    default:
        mb.box({-h.x, 0.0f, -h.z}, {h.x, info.size.y * 0.95f, h.z}, c, redline::Material::Plain);
    }
    return std::move(mb.data());
}

KitModels loadKitModels(redline::TextureLibrary& textures)
{
    // Each kit's baked maps go into one texture set, an atlas of 512 px tiles
    // (4 x 4 on a 2048 sheet): the library makes every set the same size, so
    // forty props with their own small maps would take forty full sets of
    // video memory (about 10 MB each) for what fits in a few.
    constexpr int kSheet = 2048, kTile = 512, kPerRow = kSheet / kTile, kTiles = kPerRow * kPerRow;
    struct Atlas {
        std::string kit;
        std::shared_ptr<std::vector<uint8_t>> colour, arm;
        int used = 0;
        std::vector<int> props; // which props use it
    };
    std::vector<Atlas> atlases;
    auto atlasFor = [&](const char* kit) -> Atlas& {
        for (Atlas& a : atlases)
            if (a.kit == kit && a.used < kTiles)
                return a;
        Atlas a;
        a.kit = kit;
        a.colour = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(128));
        a.arm = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(255));
        atlases.push_back(std::move(a));
        return atlases.back();
    };
    auto blit = [](std::vector<uint8_t>& sheet, const redline::image::Rgba& img, int x0, int y0) {
        for (uint32_t y = 0; y < img.height; ++y)
            std::memcpy(sheet.data() + (size_t(y0 + int(y)) * kSheet + size_t(x0)) * 4, img.pixels.data() + size_t(y) * img.width * 4,
                        size_t(img.width) * 4);
    };

    KitModels out;
    int loaded = 0, atlased = 0;
    std::vector<int> atlasOf(size_t(KitProp::Count), -1);
    for (int k = 0; k < int(KitProp::Count); ++k) {
        const KitProp id = KitProp(k);
        const KitPropInfo& info = kitPropInfo(id);
        out.far[size_t(k)] = kitPropSimpleMesh(id);
        const std::string dir = std::string("models/redline_kits/") + info.kit + "/" + info.name + "/";
        const std::string path = dir + info.name + ".gltf";
        redline::ModelLoadOptions opt;
        opt.groundAtZero = !info.wall;
        opt.centerXZ = !info.wall;
        std::string error;
        redline::MeshData data;
        // Its own maps, if they fit a tile: then the model is loaded against a
        // scratch library and its UVs moved into the atlas.
        const redline::image::Rgba colour = redline::image::read(redline::assetPath(dir + info.name + "_color.png"));
        const redline::image::Rgba arm = redline::image::read(redline::assetPath(dir + info.name + "_arm.png"));
        const bool tile = !colour.empty() && colour.width == arm.width && colour.height == arm.height && colour.width <= uint32_t(kTile) &&
                          colour.height <= uint32_t(kTile);
        redline::TextureLibrary scratch;
        if (redline::loadGltfModel(redline::assetPath(path), tile ? scratch : textures, data, opt, &error)) {
            if (tile) {
                Atlas& a = atlasFor(info.kit);
                const int slot = a.used++;
                const int x0 = (slot % kPerRow) * kTile, y0 = (slot / kPerRow) * kTile;
                blit(*a.colour, colour, x0, y0);
                blit(*a.arm, arm, x0, y0);
                const glm::vec2 origin{float(x0) / kSheet, float(y0) / kSheet};
                const glm::vec2 scale{float(colour.width) / kSheet, float(colour.height) / kSheet};
                for (redline::Vertex& v : data.vertices)
                    if (v.layer >= 0.0f)
                        v.uv = origin + glm::clamp(v.uv, glm::vec2(0.0f), glm::vec2(1.0f)) * scale; // baked UVs are 0..1
                atlasOf[size_t(k)] = int(&a - atlases.data());
                ++atlased;
            }
            addGlow(data, id);
            out.near[size_t(k)] = std::move(data);
            ++loaded;
        } else {
            redline::log::warn("Kit prop model missing (using a simple stand-in): " + error);
            out.near[size_t(k)] = kitPropSimpleMesh(id);
        }
    }
    // The sheets as texture sets, and every atlased model's vertices pointed at its sheet.
    std::vector<int> layers;
    for (const Atlas& a : atlases) {
        redline::TextureLayerDesc d;
        d.name = "kit_atlas_" + a.kit + "_" + std::to_string(&a - atlases.data());
        d.albedoPixels = a.colour;
        d.armPixels = a.arm;
        d.pixelsWidth = d.pixelsHeight = kSheet;
        d.tileMetres = 1.0f;
        layers.push_back(textures.add(d));
    }
    for (int k = 0; k < int(KitProp::Count); ++k)
        if (atlasOf[size_t(k)] >= 0)
            for (redline::Vertex& v : out.near[size_t(k)].vertices)
                if (v.layer >= 0.0f)
                    v.layer = float(layers[size_t(atlasOf[size_t(k)])]);
    char msg[128];
    std::snprintf(msg, sizeof msg, "Prop kits: %d of %d models, %d in %zu atlas sheets", loaded, int(KitProp::Count), atlased,
                  atlases.size());
    redline::log::info(msg);
    return out;
}

bool kitPropCollider(const PlacedProp& p, glm::vec3& min, glm::vec3& max)
{
    const KitPropInfo& info = kitPropInfo(p.id);
    if (!info.collides)
        return false;
    const float c = std::abs(std::cos(p.yaw)), s = std::abs(std::sin(p.yaw));
    const float hx = 0.5f * (info.size.x * c + info.size.z * s), hz = 0.5f * (info.size.x * s + info.size.z * c);
    min = p.position + glm::vec3(-hx, 0.0f, -hz);
    max = p.position + glm::vec3(hx, info.size.y, hz);
    return true;
}

} // namespace sandbox::props
