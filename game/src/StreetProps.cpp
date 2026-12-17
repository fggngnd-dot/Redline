#include "StreetProps.h"
#include "Random.h"

#include <cmath>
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
    default: mb.cylinder({0, 0, 0}, 0.35f, 0.02f, iron, redline::Material::Plain, 16); break;
    }
    return std::move(mb.data());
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
    default: return 150.0f;
    }
}

bool streetPropCollider(const StreetProp& p, glm::vec3& min, glm::vec3& max)
{
    glm::vec3 half;
    float height;
    switch (p.kind) {
    case StreetPropKind::Lamp: half = {0.16f, 0, 0.16f}; height = 3.8f; break;
    case StreetPropKind::Hydrant: half = {0.2f, 0, 0.2f}; height = 0.8f; break;
    case StreetPropKind::TrashCan: half = {0.3f, 0, 0.3f}; height = 0.9f; break;
    case StreetPropKind::Bench: half = {1.15f, 0, 0.3f}; height = 0.8f; break;
    case StreetPropKind::UtilityBox: half = {0.45f, 0, 0.3f}; height = 1.15f; break;
    default: return false;
    }
    if (std::abs(std::sin(p.yaw)) > 0.7f) // turned a quarter: swap the sides
        std::swap(half.x, half.z);
    min = p.position + glm::vec3(-half.x, 0.0f, -half.z);
    max = p.position + glm::vec3(half.x, height, half.z);
    return true;
}

void streetPropsForBlock(const World& world, int bx, int bz, std::vector<StreetProp>& out)
{
    const WorldSettings& s = world.settings();
    const BlockPlan b = world.planBlock(bx, bz);
    const float rw = world.roadWidth(), pitch = world.pitch();
    const float cx = world.origin().x + float(bx) * pitch, cz = world.origin().y + float(bz) * pitch;

    // Manhole covers in the roads on this block's low sides, in a lane.
    Random road(hashOf(s.seed, 61, bx, bz));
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
}

} // namespace sandbox
