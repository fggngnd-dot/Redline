#include "props/PropKit.h"

#include <cmath>
#include <cstdio>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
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
};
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
    default: return {0.45f, 0.45f, 0.45f};
    }
}
} // namespace

const KitPropInfo& kitPropInfo(KitProp id)
{
    return kInfo[size_t(id)];
}

redline::MeshData kitPropSimpleMesh(KitProp id)
{
    const KitPropInfo& info = kitPropInfo(id);
    redline::MeshBuilder mb;
    const glm::vec3 c = standInColour(id);
    const glm::vec3 h{info.size.x * 0.45f, 0.0f, info.size.z * 0.45f};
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
    KitModels out;
    int loaded = 0;
    for (int k = 0; k < int(KitProp::Count); ++k) {
        const KitProp id = KitProp(k);
        const KitPropInfo& info = kitPropInfo(id);
        out.far[size_t(k)] = kitPropSimpleMesh(id);
        const std::string path = std::string("models/redline_kits/") + info.kit + "/" + info.name + "/" + info.name + ".gltf";
        redline::ModelLoadOptions opt;
        opt.groundAtZero = true;
        opt.centerXZ = true;
        std::string error;
        redline::MeshData data;
        if (redline::loadGltfModel(redline::assetPath(path), textures, data, opt, &error)) {
            out.near[size_t(k)] = std::move(data);
            ++loaded;
        } else {
            redline::log::warn("Kit prop model missing (using a simple stand-in): " + error);
            out.near[size_t(k)] = kitPropSimpleMesh(id);
        }
    }
    char msg[96];
    std::snprintf(msg, sizeof msg, "Prop kits: %d of %d models", loaded, int(KitProp::Count));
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
