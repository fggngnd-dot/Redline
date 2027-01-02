#include "StreetProps.h"

#include <unordered_set>

#include <mutex>
#include <shared_mutex>
#include "Random.h"
#include "springfield/StreetDressing.h"
#include "buildings/Collection.h"
#include "props/StreetKit.h"

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <glm/glm.hpp>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Model.h>
#include <string>

namespace sandbox {

namespace {

constexpr float kHalfPi = 1.57079633f;

struct ModelFile {
    const char* path;
    std::vector<std::string> nodes;
};

ModelFile modelFile(StreetPropKind kind)
{
    switch (kind) {
    case StreetPropKind::Lamp: return {"models/street_lamp_01/street_lamp_01_1k.gltf", {}};
    case StreetPropKind::Hydrant:
        return {"models/fire_hydrant/fire_hydrant_1k.gltf",
                {"fire_hydrant_aged", "fire_hydrant_cap_01_aged", "fire_hydrant_cap_02_aged", "fire_hydrant_cap_03_aged"}};
    case StreetPropKind::TrashCan:
        return {"models/metal_trash_can/metal_trash_can_1k.gltf",
                {"metal_trash_can", "metal_trash_can_handle_left", "metal_trash_can_handle_right"}};
    case StreetPropKind::Bench:
        return {"models/modular_street_seating/modular_street_seating_1k.gltf",
                {"legs_single", "legs_double", "crossbar", "back_support_r", "back_support_l", "arm_rest_01",
                 "arm_rest_02", "seat", "seat_back"}};
    case StreetPropKind::UtilityBox: return {"models/utility_box_01/utility_box_01_1k.gltf", {}};
    case StreetPropKind::StopSign:
    case StreetPropKind::StopSignYellow:
    case StreetPropKind::Payphone: return {"", {}}; // built in code (streetPropSimpleMesh)
    case StreetPropKind::Dumpster: return {"models/redline_props/dumpster/dumpster.gltf", {}};
    case StreetPropKind::Newsboxes: return {"models/redline_props/newsboxes/newsboxes.gltf", {}};
    case StreetPropKind::ParkingMeter: return {"models/redline_props/parking_meter/parking_meter.gltf", {}};
    case StreetPropKind::BikeRack: return {"models/redline_props/bike_rack/bike_rack.gltf", {}};
    case StreetPropKind::TrashBags: return {"models/redline_props/trash_bags/trash_bags.gltf", {}};
    case StreetPropKind::Mailbox: return {"models/redline_props/mailbox/mailbox.gltf", {}};
    case StreetPropKind::Pallets: return {"models/redline_props/pallets/pallets.gltf", {}};
    default: return {"models/water_manhole_cover/water_manhole_cover_1k.gltf", {}};
    }
}

// Simple shapes for when a model's files are missing.
} // namespace

redline::MeshData streetPropSimpleMesh(StreetPropKind kind)
{
    redline::MeshBuilder mb;
    const glm::vec3 iron{0.15f, 0.15f, 0.16f};
    switch (kind) {
    case StreetPropKind::Lamp: {
        const glm::vec3 black{0.03f, 0.03f, 0.035f};
        std::vector<redline::LoftRing> post = {{{0, 0, 0}, 0.16f, 0.16f, black},   {{0, 0.5f, 0}, 0.12f, 0.12f, black},
                                               {{0, 0.7f, 0}, 0.07f, 0.07f, black}, {{0, 3.1f, 0}, 0.05f, 0.05f, black},
                                               {{0, 3.2f, 0}, 0.12f, 0.12f, black}, {{0, 3.6f, 0}, 0.15f, 0.15f, black},
                                               {{0, 3.87f, 0}, 0.02f, 0.02f, black}};
        mb.loft(post, {1, 0, 0}, {0, 0, -1}, 8, redline::Material::Plain, true, true);
        mb.box({-0.34f, 2.95f, -0.02f}, {0.34f, 2.99f, 0.02f}, black, redline::Material::Plain);
        break;
    }
    case StreetPropKind::Hydrant:
        mb.cylinder({0, 0, 0}, 0.15f, 0.75f, {0.75f, 0.6f, 0.1f}, redline::Material::Plain, 12);
        break;
    case StreetPropKind::TrashCan:
        mb.cylinder({0, 0, 0}, 0.28f, 0.85f, {0.35f, 0.36f, 0.35f}, redline::Material::Plain, 16);
        break;
    case StreetPropKind::Bench:
        mb.box({-1.15f, 0.42f, -0.25f}, {1.15f, 0.47f, 0.25f}, {0.45f, 0.3f, 0.2f}, redline::Material::Plain);
        mb.box({-1.1f, 0.0f, -0.05f}, {1.1f, 0.42f, 0.05f}, iron, redline::Material::Plain);
        break;
    case StreetPropKind::UtilityBox:
        mb.box({-0.4f, 0.0f, -0.25f}, {0.4f, 1.1f, 0.25f}, {0.5f, 0.52f, 0.48f}, redline::Material::Plain);
        break;
    case StreetPropKind::Payphone: {
        // A street payphone on its pedestal: steel housing under a hood with a blue
        // "phone" panel, the handset hung on the left, a keypad and coin slot (front = +Z).
        const glm::vec3 steel{0.62f, 0.63f, 0.65f}, dark{0.08f, 0.08f, 0.09f}, blue{0.08f, 0.25f, 0.65f};
        mb.box({-0.07f, 0.0f, -0.07f}, {0.07f, 1.0f, 0.07f}, dark, redline::Material::Plain);          // pedestal
        mb.box({-0.18f, 0.0f, -0.18f}, {0.18f, 0.06f, 0.18f}, dark, redline::Material::Plain);         // foot plate
        mb.box({-0.24f, 0.98f, -0.16f}, {0.24f, 1.62f, 0.12f}, steel, redline::Material::Metal);       // housing
        mb.box({-0.34f, 1.62f, -0.2f}, {0.34f, 1.68f, 0.3f}, dark, redline::Material::Plain);          // hood
        mb.box({-0.34f, 0.95f, -0.2f}, {-0.3f, 1.68f, 0.3f}, dark, redline::Material::Plain);          // side wings
        mb.box({0.3f, 0.95f, -0.2f}, {0.34f, 1.68f, 0.3f}, dark, redline::Material::Plain);
        mb.box({-0.34f, 1.68f, -0.2f}, {0.34f, 1.86f, 0.3f}, blue, redline::Material::Emissive);       // lit sign
        mb.box({-0.06f, 1.2f, 0.12f}, {0.1f, 1.42f, 0.14f}, {0.75f, 0.76f, 0.78f}, redline::Material::Metal); // keypad
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 3; ++c)
                mb.box({-0.045f + float(c) * 0.05f, 1.23f + float(r) * 0.05f, 0.14f}, {-0.015f + float(c) * 0.05f, 1.26f + float(r) * 0.05f, 0.15f},
                       dark, redline::Material::Plain);
        mb.box({0.13f, 1.44f, 0.12f}, {0.19f, 1.5f, 0.13f}, dark, redline::Material::Plain);           // coin slot
        mb.box({-0.06f, 1.46f, 0.12f}, {0.1f, 1.56f, 0.125f}, {0.15f, 0.3f, 0.2f}, redline::Material::Emissive); // little display
        mb.box({-0.23f, 1.12f, 0.12f}, {-0.15f, 1.5f, 0.2f}, dark, redline::Material::Plain);          // handset
        mb.box({-0.25f, 1.1f, 0.14f}, {-0.13f, 1.16f, 0.22f}, dark, redline::Material::Plain);
        mb.box({-0.25f, 1.46f, 0.14f}, {-0.13f, 1.52f, 0.22f}, dark, redline::Material::Plain);
        mb.box({-0.2f, 1.0f, 0.12f}, {-0.18f, 1.12f, 0.14f}, {0.55f, 0.56f, 0.58f}, redline::Material::Metal); // the cord
        break;
    }
    case StreetPropKind::Dumpster:
        mb.box({-0.95f, 0.15f, -0.55f}, {0.95f, 1.3f, 0.6f}, {0.05f, 0.14f, 0.07f}, redline::Material::Plain);
        break;
    case StreetPropKind::Newsboxes:
        mb.box({-0.75f, 0.0f, -0.2f}, {-0.29f, 1.05f, 0.2f}, {0.42f, 0.04f, 0.03f}, redline::Material::Plain);
        mb.box({-0.23f, 0.0f, -0.2f}, {0.23f, 1.08f, 0.2f}, {0.04f, 0.1f, 0.3f}, redline::Material::Plain);
        mb.box({0.29f, 0.0f, -0.2f}, {0.75f, 1.0f, 0.2f}, {0.6f, 0.45f, 0.05f}, redline::Material::Plain);
        break;
    case StreetPropKind::ParkingMeter:
        mb.box({-0.035f, 0.0f, -0.035f}, {0.035f, 1.1f, 0.035f}, {0.18f, 0.19f, 0.2f}, redline::Material::Plain);
        mb.box({-0.1f, 1.08f, -0.075f}, {0.1f, 1.44f, 0.075f}, {0.18f, 0.19f, 0.2f}, redline::Material::Plain);
        break;
    case StreetPropKind::BikeRack:
        for (float x : {-0.9f, 0.0f, 0.9f})
            mb.box({x - 0.33f, 0.0f, -0.03f}, {x + 0.33f, 0.95f, 0.03f}, {0.45f, 0.46f, 0.47f}, redline::Material::Plain);
        break;
    case StreetPropKind::TrashBags:
        mb.box({-0.8f, 0.0f, -0.4f}, {0.85f, 0.55f, 0.85f}, {0.02f, 0.02f, 0.022f}, redline::Material::Plain);
        break;
    case StreetPropKind::Mailbox:
        mb.box({-0.25f, 0.0f, -0.25f}, {0.25f, 1.38f, 0.25f}, {0.03f, 0.08f, 0.24f}, redline::Material::Plain);
        break;
    case StreetPropKind::Pallets:
        mb.box({-0.6f, 0.0f, -0.5f}, {0.6f, 0.3f, 0.5f}, {0.36f, 0.26f, 0.16f}, redline::Material::Plain);
        mb.box({-0.55f, 0.3f, -0.45f}, {0.55f, 1.1f, 0.5f}, {0.42f, 0.3f, 0.17f}, redline::Material::Plain);
        break;
    case StreetPropKind::StopSign:
    case StreetPropKind::StopSignYellow: {
        redline::MeshData sign;
        springfield::periodStreetProp(kind, 0, false, sign);
        return sign;
    }
    default: mb.cylinder({0, 0, 0}, 0.35f, 0.02f, iron, redline::Material::Plain, 16); break;
    }
    return std::move(mb.data());
}

// A street lamp of the gaslight city (before the 1880s; our own design after the
// period's cast-iron posts): a fluted post with a crossbar for the lamplighter's
// ladder, and a four-sided glazed lantern with a vented roof, the flame at
// kStreetLampLightHeight. Front +Z.
redline::MeshData gasLantern(bool detail)
{
    redline::MeshBuilder mb;
    using redline::LoftRing;
    using redline::Material;
    const glm::vec3 iron{0.05f, 0.055f, 0.05f}, ironLit = iron * 1.6f;
    const int seg = detail ? 14 : 6;
    std::vector<LoftRing> post = {
        {{0, 0.00f, 0}, 0.16f, 0.16f, iron},    {{0, 0.12f, 0}, 0.16f, 0.16f, iron},   // base
        {{0, 0.18f, 0}, 0.12f, 0.12f, ironLit}, {{0, 0.30f, 0}, 0.075f, 0.075f, iron}, // its moulding
        {{0, 2.70f, 0}, 0.055f, 0.055f, iron},  {{0, 2.76f, 0}, 0.08f, 0.08f, ironLit}, // shaft and collar
        {{0, 2.95f, 0}, 0.05f, 0.05f, iron},    {{0, 3.02f, 0}, 0.12f, 0.12f, iron},   // the lantern's seat
    };
    mb.loft(post, {1, 0, 0}, {0, 0, -1}, seg, Material::Metal, true, true);
    // The ladder bar.
    mb.box({-0.34f, 2.62f, -0.018f}, {0.34f, 2.66f, 0.018f}, iron, Material::Metal);
    // The lantern: four glass sides wider at the top, iron corners, a pyramid roof and its vent.
    const float y0 = 3.04f, y1 = 3.62f, b = 0.12f, t = 0.17f;
    const glm::vec3 glass{0.16f, 0.13f, 0.08f}; // lit by the flame (Emissive is brighter at night)
    for (int i = 0; i < 4; ++i) {
        const float a = float(i) * 1.5707963f;
        const glm::vec3 u(std::cos(a), 0, std::sin(a)), n(-std::sin(a), 0, std::cos(a));
        const glm::vec3 p0 = n * b - u * b + glm::vec3(0, y0, 0), p1 = n * b + u * b + glm::vec3(0, y0, 0);
        const glm::vec3 p2 = n * t + u * t + glm::vec3(0, y1, 0), p3 = n * t - u * t + glm::vec3(0, y1, 0);
        mb.quad(p0, p1, p2, p3, glass, Material::Emissive);
        mb.quad(p1, p0, p3, p2, glass, Material::Emissive);
        // The corner bar.
        const glm::vec3 c0 = n * b + u * b + glm::vec3(0, y0, 0), c1 = n * t + u * t + glm::vec3(0, y1, 0);
        mb.box(glm::min(c0, c1) - glm::vec3(0.012f), glm::max(c0, c1) + glm::vec3(0.012f), iron, Material::Metal);
    }
    mb.box({-t - 0.02f, y1, -t - 0.02f}, {t + 0.02f, y1 + 0.035f, t + 0.02f}, ironLit, Material::Metal); // the rim
    std::vector<LoftRing> roof = {
        {{0, y1 + 0.035f, 0}, t + 0.02f, t + 0.02f, iron}, {{0, y1 + 0.2f, 0}, 0.04f, 0.04f, iron},
        {{0, y1 + 0.26f, 0}, 0.05f, 0.05f, ironLit},       {{0, y1 + 0.3f, 0}, 0.01f, 0.01f, iron},
    };
    mb.loft(roof, {1, 0, 0}, {0, 0, -1}, 4, Material::Metal, false, true);
    return std::move(mb.data());
}

// A fire plug of the 1860s-80s (our own design after the period's cast-iron
// post hydrants): a tall fluted column, a domed bonnet with the operating nut,
// one hose outlet with its chained cap, painted iron black. Front +Z.
redline::MeshData postHydrant(bool detail)
{
    redline::MeshBuilder mb;
    using redline::LoftRing;
    using redline::Material;
    const glm::vec3 iron{0.045f, 0.05f, 0.048f}, rim = iron * 1.7f, brass{0.42f, 0.32f, 0.12f};
    const int seg = detail ? 16 : 8;
    std::vector<LoftRing> body = {
        {{0, 0.00f, 0}, 0.17f, 0.17f, iron}, {{0, 0.07f, 0}, 0.17f, 0.17f, iron},   // the foot flange
        {{0, 0.10f, 0}, 0.12f, 0.12f, rim},  {{0, 0.16f, 0}, 0.10f, 0.10f, iron},   // and its moulding
        {{0, 0.86f, 0}, 0.095f, 0.095f, iron}, {{0, 0.90f, 0}, 0.125f, 0.125f, rim}, // barrel and collar
        {{0, 0.96f, 0}, 0.12f, 0.12f, iron}, {{0, 1.06f, 0}, 0.09f, 0.09f, iron},   // the bonnet's dome
        {{0, 1.10f, 0}, 0.04f, 0.04f, iron},
    };
    mb.loft(body, {1, 0, 0}, {0, 0, -1}, seg, Material::Metal, true, false);
    mb.box({-0.025f, 1.10f, -0.025f}, {0.025f, 1.15f, 0.025f}, rim, Material::Metal); // operating nut
    // The hose outlet facing the street, its cap on a short chain.
    std::vector<LoftRing> outlet = {
        {{0, 0.62f, 0.08f}, 0.055f, 0.055f, iron}, {{0, 0.62f, 0.17f}, 0.05f, 0.05f, iron},
        {{0, 0.62f, 0.18f}, 0.062f, 0.062f, brass}, {{0, 0.62f, 0.22f}, 0.062f, 0.062f, brass},
    };
    mb.loft(outlet, {1, 0, 0}, {0, 1, 0}, seg, Material::Metal, false, true);
    if (detail)
        mb.box({0.055f, 0.56f, 0.12f}, {0.065f, 0.62f, 0.2f}, iron, Material::Metal); // the chain
    return std::move(mb.data());
}

bool streetPropMeshFor(const World& world, StreetPropKind kind, bool detail, redline::MeshData& out)
{
    const int year = world.settings().year;
    if (kind == StreetPropKind::Lamp && year != 0 && year < kElectricStreetLights) {
        out = gasLantern(detail);
        return true;
    }
    if (kind == StreetPropKind::Hydrant && year != 0 && year < kModernHydrants) {
        out = postHydrant(detail);
        return true;
    }
    return year != 0 && springfield::periodStreetProp(kind, year, detail, out);
}

float streetPropDetailDistance(StreetPropKind kind)
{
    return kind == StreetPropKind::Lamp ? 70.0f : 45.0f;
}

std::array<redline::MeshData, size_t(StreetPropKind::Count)> loadStreetPropModels(redline::TextureLibrary& textures)
{
    std::array<redline::MeshData, size_t(StreetPropKind::Count)> out;
    for (int k = 0; k < int(StreetPropKind::Count); ++k) {
        const auto kind = StreetPropKind(k);
        const ModelFile file = modelFile(kind);
        if (!file.path || !*file.path) {
            out[size_t(k)] = streetPropSimpleMesh(kind);
            continue;
        }
        redline::ModelLoadOptions opt;
        opt.groundAtZero = true;
        opt.centerXZ = true;
        opt.nodes = file.nodes;
        std::string error;
        redline::MeshData data;
        if (redline::loadGltfModel(redline::assetPath(file.path), textures, data, opt, &error)) {
            const glm::vec3 size = data.bounds.max - data.bounds.min;
            char msg[256];
            std::snprintf(msg, sizeof msg, "Model %s: %zu triangles, %.2f x %.2f x %.2f m", file.path,
                          data.indices.size() / 3, double(size.x), double(size.y), double(size.z));
            redline::log::info(msg);
            out[size_t(k)] = std::move(data);
        } else {
            redline::log::warn("Street prop model missing (using a simple stand-in): " + error);
            out[size_t(k)] = streetPropSimpleMesh(kind);
        }
    }
    return out;
}

float streetPropDrawDistance(StreetPropKind kind)
{
    switch (kind) {
    case StreetPropKind::Lamp: return 260.0f;
    case StreetPropKind::Manhole: return 90.0f;
    case StreetPropKind::ParkingMeter:
    case StreetPropKind::TrashBags: return 110.0f;
    default: return 150.0f;
    }
}

namespace {
std::shared_mutex g_knockedMutex;
std::unordered_set<uint64_t> g_knocked;
} // namespace

uint64_t streetPropId(const StreetProp& p)
{
    const auto q = [](float v) { return uint64_t(uint32_t(int32_t(std::lround(v * 20.0f)))); };
    return (q(p.position.x) * 0x9E3779B97F4A7C15ull) ^ (q(p.position.z) * 0xC2B2AE3D27D4EB4Full) ^ (uint64_t(p.kind) << 56);
}

void setStreetPropKnocked(const StreetProp& p, bool knocked)
{
    std::unique_lock lock(g_knockedMutex);
    if (knocked)
        g_knocked.insert(streetPropId(p));
    else
        g_knocked.erase(streetPropId(p));
}

bool streetPropKnocked(const StreetProp& p)
{
    std::shared_lock lock(g_knockedMutex);
    return !g_knocked.empty() && g_knocked.count(streetPropId(p)) != 0;
}

bool anyStreetPropsKnocked()
{
    std::shared_lock lock(g_knockedMutex);
    return !g_knocked.empty();
}

bool streetPropCollider(const StreetProp& p, glm::vec3& min, glm::vec3& max)
{
    glm::vec3 half;
    float height;
    switch (p.kind) {
    // (The kinds below that are solid take vvslov's model's own boxes when it stands there.)
    case StreetPropKind::Lamp: case StreetPropKind::Hydrant: case StreetPropKind::TrashCan: case StreetPropKind::Bench:
    case StreetPropKind::UtilityBox: case StreetPropKind::Payphone: case StreetPropKind::Dumpster:
        if (streetkit::collider(p, min, max))
            return true;
        break;
    default: break;
    }
    switch (p.kind) {
    case StreetPropKind::Lamp: half = {0.16f, 0, 0.16f}; height = 3.8f; break;
    case StreetPropKind::Hydrant: half = {0.2f, 0, 0.2f}; height = 0.8f; break;
    case StreetPropKind::TrashCan: half = {0.3f, 0, 0.3f}; height = 0.9f; break;
    case StreetPropKind::Bench: half = {1.15f, 0, 0.3f}; height = 0.8f; break;
    case StreetPropKind::UtilityBox: half = {0.45f, 0, 0.3f}; height = 1.15f; break;
    case StreetPropKind::Payphone: half = {0.3f, 0, 0.22f}; height = 1.8f; break;
    case StreetPropKind::Dumpster: half = {1.0f, 0, 0.64f}; height = 1.35f; break;
    case StreetPropKind::Pallets: half = {0.62f, 0, 0.55f}; height = 1.15f; break;
    // Not solid (yet): manholes; trash bags (soft: walked and driven over);
    // and the kerbside dressing (parking meters every few metres, bike racks,
    // newspaper boxes, mailboxes), which as solid posts walled off the kerb:
    // cars could no longer mount the sidewalk and emergency vehicles got
    // stuck pulling over. Until they can be knocked over, cars pass them.
    default: return false;
    }
    if (std::abs(std::sin(p.yaw)) > 0.7f) // turned a quarter: swap the sides
        std::swap(half.x, half.z);
    min = p.position + glm::vec3(-half.x, 0.0f, -half.z);
    max = p.position + glm::vec3(half.x, height, half.z);
    return true;
}

namespace {
// The drawn size of the kerbside kinds (their stand-in shapes, which the Blender models match), around where
// they stand, before turning.
bool dressingBox(StreetPropKind kind, glm::vec3& lo, glm::vec3& hi)
{
    switch (kind) {
    case StreetPropKind::ParkingMeter: lo = {-0.1f, 0.0f, -0.075f}; hi = {0.1f, 1.44f, 0.075f}; return true;
    case StreetPropKind::Newsboxes: lo = {-0.75f, 0.0f, -0.2f}; hi = {0.75f, 1.08f, 0.2f}; return true;
    case StreetPropKind::Mailbox: lo = {-0.25f, 0.0f, -0.25f}; hi = {0.25f, 1.38f, 0.25f}; return true;
    case StreetPropKind::BikeRack: lo = {-1.23f, 0.0f, -0.03f}; hi = {1.23f, 0.95f, 0.03f}; return true;
    default: return false;
    }
}

struct DressingCache {
    std::mutex lock;
    const World* world = nullptr;
    int bx = INT32_MIN, bz = INT32_MIN;
    std::vector<StreetProp> props; // the 3 x 3 blocks round (bx, bz)
};
} // namespace

float streetDressingSweep(const World& world, const glm::vec3& from, const glm::vec3& to, float radius)
{
    static DressingCache cache;
    std::lock_guard<std::mutex> guard(cache.lock);
    const int bx = world.blockX(from.x), bz = world.blockZ(from.z);
    if (cache.world != &world || cache.bx != bx || cache.bz != bz) {
        cache.world = &world;
        cache.bx = bx;
        cache.bz = bz;
        cache.props.clear();
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                streetPropsForBlock(world, bx + dx, bz + dz, cache.props);
    }
    const glm::vec3 d = to - from;
    float best = 1.0f;
    for (const StreetProp& p : cache.props) {
        glm::vec3 lo, hi;
        if (!dressingBox(p.kind, lo, hi) || streetPropKnocked(p))
            continue;
        if (std::abs(std::sin(p.yaw)) > 0.7f) { // turned a quarter: swap the sides (as streetPropCollider does)
            std::swap(lo.x, lo.z);
            std::swap(hi.x, hi.z);
        }
        lo += p.position - glm::vec3(radius);
        hi += p.position + glm::vec3(radius);
        // Ray against the grown box (slabs).
        float t0 = 0.0f, t1 = 1.0f;
        bool inside = true, miss = false;
        for (int a = 0; a < 3 && !miss; ++a) {
            inside = inside && from[a] > lo[a] && from[a] < hi[a];
            if (std::abs(d[a]) < 1e-6f) {
                miss = from[a] < lo[a] || from[a] > hi[a];
                continue;
            }
            float ta = (lo[a] - from[a]) / d[a], tb = (hi[a] - from[a]) / d[a];
            if (ta > tb)
                std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            miss = t0 > t1;
        }
        if (!miss && !inside)
            best = std::min(best, t0);
    }
    return best;
}

namespace {
void olderStreetPropsForBlock(const World& world, int bx, int bz, std::vector<StreetProp>& out);
} // namespace

void streetPropsForBlock(const World& world, int bx, int bz, std::vector<StreetProp>& out)
{
    const size_t first = out.size();
    olderStreetPropsForBlock(world, bx, bz, out);
    // vvslov's street props where they've been fetched (each its own piece, state and colour).
    streetkit::dress(world, world.planBlock(bx, bz), out, first);
}

namespace {
void olderStreetPropsForBlock(const World& world, int bx, int bz, std::vector<StreetProp>& out)
{
    const WorldSettings& s = world.settings();
    const BlockPlan b = world.planBlock(bx, bz);
    const float rw = world.roadWidth(), pitch = world.pitch();
    const float cx = world.origin().x + float(bx) * pitch, cz = world.origin().y + float(bz) * pitch;

    // Manhole covers in the roads on this block's low sides, in a lane.
    Random road(hashOf(s.seed, 61, legacyBlock(bx), legacyBlock(bz)));
    if (world.roadX(bx, bz) == RoadKind::Street && road.chance(0.7f))
        out.push_back({StreetPropKind::Manhole,
                       {cx + rw + road.range(8.0f, pitch - rw - 8.0f), 0.0f, cz + rw * 0.5f + s.laneWidth * road.range(-1.5f, 1.5f)},
                       road.range(0.0f, 6.28f)});
    if (world.roadZ(bx, bz) == RoadKind::Street && road.chance(0.7f))
        out.push_back({StreetPropKind::Manhole,
                       {cx + rw * 0.5f + s.laneWidth * road.range(-1.5f, 1.5f), 0.0f, cz + rw + road.range(8.0f, pitch - rw - 8.0f)},
                       road.range(0.0f, 6.28f)});

    if (b.kind != BlockKind::Urban && b.kind != BlockKind::Park)
        return; // sidewalk furniture only round city blocks
    const float k = s.kerbHeight;
    const size_t firstOnSidewalk = out.size();
    // Each sidewalk edge: start corner, direction along it, direction out to the road.
    struct Edge { glm::vec3 start, dir, out; float length; };
    const Edge edges[] = {
        {{b.x0, k, b.z0}, {1, 0, 0}, {0, 0, -1}, b.x1 - b.x0},
        {{b.x1, k, b.z1}, {-1, 0, 0}, {0, 0, 1}, b.x1 - b.x0},
        {{b.x0, k, b.z1}, {0, 0, -1}, {-1, 0, 0}, b.z1 - b.z0},
        {{b.x1, k, b.z0}, {0, 0, 1}, {1, 0, 0}, b.z1 - b.z0},
    };
    Random rng(hashOf(b.seed, 62));
    for (const Edge& e : edges) {
        // Yaw that turns a model's +Z toward the road.
        const float faceRoad = std::atan2(e.out.x, e.out.z);
        // Lamps every 22 m (trees stand between them; see WorldMeshes.cpp).
        for (float t = 9.0f; t < e.length - 8.0f; t += 22.0f)
            out.push_back({StreetPropKind::Lamp, e.start + e.dir * t - e.out * 0.6f, faceRoad});
        if (rng.chance(0.6f))
            out.push_back({StreetPropKind::Hydrant, e.start + e.dir * 5.5f - e.out * 0.7f, rng.range(0.0f, 6.28f)});
        if (rng.chance(0.7f))
            out.push_back({StreetPropKind::TrashCan, e.start + e.dir * (e.length - 6.0f) - e.out * 0.8f, rng.range(0.0f, 6.28f)});
        if (b.density > 0.25f && e.length > 40.0f && rng.chance(0.35f))
            out.push_back({StreetPropKind::Bench, e.start + e.dir * 25.5f - e.out * 1.6f, faceRoad});
        if (e.length > 40.0f && rng.chance(0.2f))
            out.push_back({StreetPropKind::UtilityBox, e.start + e.dir * 36.0f - e.out * 0.7f, faceRoad + kHalfPi});
    }
    // Now and then a payphone near a corner, its front to the sidewalk (its own dice,
    // so the other props stay where they were).
    Random phones(hashOf(b.seed, 63));
    if (b.density > 0.2f && phones.chance(0.45f)) {
        const Edge& e = edges[size_t(phones.range(0, 3))];
        if (e.length > 30.0f)
            out.push_back({StreetPropKind::Payphone, e.start + e.dir * 13.0f - e.out * 0.9f, std::atan2(e.out.x, e.out.z) + 3.14159265f});
    }

    // Shy Town set dressing (look step 11), on its own dice so everything
    // above stays where it was. Along the kerb: parking meters on busy
    // streets, bike racks, newspaper boxes and mailboxes near the corners.
    // Against the buildings: trash bags out for collection, dumpsters, and
    // pallets of boxes in the industrial districts.
    Random dress(hashOf(b.seed, 64));
    const bool industrial = b.style == DistrictKind::Industrial;
    auto shopAt = [&](glm::vec3 p) {
        for (const Lot& lot : b.lots)
            if (p.x >= lot.x0 - 1.0f && p.x <= lot.x1 + 1.0f && p.z >= lot.z0 - 1.0f && p.z <= lot.z1 + 1.0f)
                return lot.shop != ShopKind::None || lot.place != PlaceId::None;
        return false;
    };
    for (const Edge& e : edges) {
        const float faceRoad = std::atan2(e.out.x, e.out.z);
        const float faceWalk = faceRoad + 3.14159265f;
        const float along = std::atan2(-e.dir.z, e.dir.x); // model +X runs along the kerb
        auto clearOfLamps = [&](float t) { return std::fmod(t - 9.0f + 220.0f, 22.0f) > 1.6f && std::fmod(t - 9.0f + 220.0f, 22.0f) < 20.4f; };
        if (b.density > 0.3f && !industrial && dress.chance(0.55f))
            for (float t = 12.5f; t < e.length - 12.0f; t += 6.5f)
                if (clearOfLamps(t) && std::abs(t - 25.5f) > 1.6f && std::abs(t - 36.0f) > 1.2f)
                    out.push_back({StreetPropKind::ParkingMeter, e.start + e.dir * t - e.out * 0.45f, faceWalk});
        if (b.density > 0.2f && e.length > 40.0f && dress.chance(0.25f))
            out.push_back({StreetPropKind::BikeRack, e.start + e.dir * 18.0f - e.out * 1.5f, along});
        if (b.density > 0.25f && dress.chance(0.35f))
            out.push_back({StreetPropKind::Newsboxes, e.start + e.dir * (e.length - 9.5f) - e.out * 1.1f, faceWalk});
        if (b.density > 0.15f && dress.chance(0.2f))
            out.push_back({StreetPropKind::Mailbox, e.start + e.dir * 7.6f - e.out * 0.9f, faceWalk});
        // Against the building line (the sidewalk's inner edge).
        const float wallIn = s.sidewalkWidth;
        if (dress.chance(industrial ? 0.6f : 0.4f)) {
            const float t = dress.range(10.0f, std::max(e.length - 10.0f, 11.0f));
            const glm::vec3 p = e.start + e.dir * t - e.out * (wallIn - 0.65f);
            if (!shopAt(p - e.out * 2.0f))
                out.push_back({StreetPropKind::TrashBags, p, faceRoad + dress.range(-0.4f, 0.4f)});
        }
        if ((industrial || b.density < 0.6f) && dress.chance(industrial ? 0.45f : 0.18f)) {
            const float t = dress.range(12.0f, std::max(e.length - 12.0f, 13.0f));
            const glm::vec3 p = e.start + e.dir * t - e.out * (wallIn - 0.8f);
            if (!shopAt(p - e.out * 2.0f))
                out.push_back({StreetPropKind::Dumpster, p, faceRoad});
        }
        if (industrial && dress.chance(0.5f)) {
            const float t = dress.range(10.0f, std::max(e.length - 10.0f, 11.0f));
            out.push_back({StreetPropKind::Pallets, e.start + e.dir * t - e.out * (wallIn - 0.7f), faceRoad + dress.range(-0.2f, 0.2f)});
        }
    }
    // Springfield's own stop signs; then, in any town's past year, only what that year had. (Dropped at the
    // end, so what stays stands where it always has.)
    if (world.springfield() || streetkit::stopSignsFor(world)) // Shy Town's too, once vvslov's sign is fetched
        springfield::stopSignsForBlock(world, b, bx, bz, out);
    if (world.settings().year != 0) { // any town in a past year
        for (size_t i = firstOnSidewalk; i < out.size(); ++i)
            if (!world.springfield() && out[i].kind == StreetPropKind::StopSign && springfield::streetPropInYear(StreetPropKind::StopSignYellow, s.year))
                out[i].kind = StreetPropKind::StopSignYellow; // the yellow sign of 1924-1954
        out.erase(std::remove_if(out.begin() + ptrdiff_t(firstOnSidewalk), out.end(),
                                 [&](const StreetProp& p) {
                                     // The gaslight city had no litter baskets, kerbside benches or street letter boxes yet.
                                     const bool gaslight = s.year < kElectricStreetLights &&
                                                           (p.kind == StreetPropKind::TrashCan || p.kind == StreetPropKind::Bench ||
                                                            p.kind == StreetPropKind::Mailbox);
                                     // Nor did old Shy Town have the slatted green steel basket before the 1940s: its
                                     // corners had the street-cleaning department's refuse boxes (StealthView.cpp).
                                     const bool basket = !world.springfield() && p.kind == StreetPropKind::TrashCan && s.year < 1940;
                                     return gaslight || basket || !springfield::streetPropInYear(p.kind, s.year);
                                 }),
                  out.end());
    }
    // Nothing stands in the way out of a Collection car's garage or yard (buildings/Collection.h).
    if (world.settings().year == 0)
        out.erase(std::remove_if(out.begin() + ptrdiff_t(firstOnSidewalk), out.end(),
                                 [&](const StreetProp& p) { return buildings::collectionKeepsClear(world, {p.position.x, p.position.z}, 0.4f, false); }),
                  out.end());
}
} // namespace

} // namespace sandbox

namespace sandbox {

StreetLampFixture streetLampFixture(const World& world, glm::vec3 lampPosition)
{
    using redline::photometry::Fixture;
    // Hash of the lamp's spot (lamps don't move): stable choice and seed.
    const int ix = int(std::floor(lampPosition.x * 2.0f)), iz = int(std::floor(lampPosition.z * 2.0f));
    unsigned h = unsigned(ix) * 73856093u ^ unsigned(iz) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    const float u = float(h & 0xffffu) / 65535.0f;
    const float v = float((h >> 16) & 0xffffu) / 65535.0f;
    const District* d = world.districtAt({lampPosition.x, lampPosition.z});
    // The time travel game's past: incandescent globes, then mercury, then sodium.
    if (world.settings().year != 0) { // any town in a past year
        const int year = world.settings().year;
        if (year < kElectricStreetLights)
            return {Fixture::GasFlatFlame, false, h};
        return {year < 1960 ? Fixture::IncandescentPostTop : year < 1980 ? Fixture::MercuryVapour175W : Fixture::HpsPostTop70W, false, h};
    }
    Fixture f;
    if (!d)
        f = u < 0.7f ? Fixture::HpsPostTop70W : Fixture::LedPostTop4000K;
    else
        switch (d->kind) {
        case DistrictKind::Downtown: f = u < 0.72f ? Fixture::LedPostTop4000K : Fixture::CeramicMetalHalide; break;
        case DistrictKind::Midrise: f = u < 0.55f ? Fixture::LedPostTop3000K : Fixture::HpsPostTop70W; break;
        case DistrictKind::Neighbour:
            f = u < 0.80f ? Fixture::HpsPostTop70W : u < 0.97f ? Fixture::LedPostTop3000K : Fixture::MercuryVapour175W;
            break;
        case DistrictKind::Bungalow: f = u < 0.85f ? Fixture::HpsPostTop70W : Fixture::LedPostTop3000K; break;
        case DistrictKind::Industrial:
            f = u < 0.60f ? Fixture::HpsPostTop70W : u < 0.85f ? Fixture::MercuryVapour175W : Fixture::LowPressureSodium90W;
            break;
        default: f = Fixture::HpsPostTop70W; break;
        }
    // About one sodium lamp in 70 is at the end of its life and cycles.
    const bool sodium = f == Fixture::HpsPostTop70W;
    return {f, sodium && v < 0.014f, h};
}

} // namespace sandbox
