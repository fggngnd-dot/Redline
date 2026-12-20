#include "redline/Model.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#define _CRT_SECURE_NO_WARNINGS
#endif
#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace redline {

namespace {

std::string imagePath(const std::filesystem::path& dir, const cgltf_texture_view& view)
{
    if (!view.texture || !view.texture->image || !view.texture->image->uri)
        return {};
    std::string uri = view.texture->image->uri;
    // Undo URL escaping of spaces, the only one model files commonly use.
    for (size_t p; (p = uri.find("%20")) != std::string::npos;)
        uri.replace(p, 3, " ");
    return (dir / uri).generic_string();
}

float linearToSrgb(float v)
{
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

} // namespace

bool loadGltfModel(const std::string& path, TextureLibrary& textures, MeshData& out, const ModelLoadOptions& opt,
                   std::string* error)
{
    auto fail = [&](const std::string& why) {
        if (error)
            *error = path + ": " + why;
        return false;
    };
    if (!fileExists(path))
        return fail("file not found");

    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success)
        return fail("not a readable glTF file");
    struct Free {
        cgltf_data* d;
        ~Free() { cgltf_free(d); }
    } guard{data};
    if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success)
        return fail("its .bin data is missing");

    const std::filesystem::path dir = std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())).parent_path();
    const std::string modelName = std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())).stem().generic_string();

    // One texture set per material.
    std::vector<int> layerOf(data->materials_count, -1);
    std::vector<glm::vec3> tintOf(data->materials_count, glm::vec3(1.0f));
    std::vector<float> roughOf(data->materials_count, 0.5f);
    for (size_t m = 0; m < data->materials_count; ++m) {
        const cgltf_material& mat = data->materials[m];
        TextureLayerDesc d;
        d.name = modelName + "/" + (mat.name ? mat.name : std::to_string(m));
        d.tileMetres = 1.0f;
        if (mat.has_pbr_metallic_roughness) {
            const auto& pbr = mat.pbr_metallic_roughness;
            d.albedo = imagePath(dir, pbr.base_color_texture);
            d.arm = imagePath(dir, pbr.metallic_roughness_texture);
            d.roughness = pbr.roughness_factor;
            d.metalness = pbr.metallic_factor;
            d.flatRoughness = pbr.roughness_factor;
            const float* c = pbr.base_color_factor;
            tintOf[m] = {linearToSrgb(c[0]), linearToSrgb(c[1]), linearToSrgb(c[2])};
            roughOf[m] = pbr.roughness_factor;
            if (d.albedo.empty()) { // colour only: keep it in the vertices
                d.flatColor = glm::vec3(1.0f);
            }
        }
        d.normal = imagePath(dir, mat.normal_texture);
        if (mat.normal_texture.texture)
            d.normalStrength = mat.normal_texture.scale;
        // No textures at all: no layer needed, the vertex colour does it.
        if (!d.albedo.empty() || !d.normal.empty() || !d.arm.empty())
            layerOf[m] = textures.add(d);
    }

    MeshData result;
    for (size_t n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh)
            continue;
        if (!opt.nodes.empty()) {
            const std::string name = node.name ? node.name : "";
            if (std::find(opt.nodes.begin(), opt.nodes.end(), name) == opt.nodes.end())
                continue;
        }
        float world[16];
        cgltf_node_transform_world(&node, world);
        const glm::mat4 M = glm::make_mat4(world);
        const glm::mat3 Mn = glm::transpose(glm::inverse(glm::mat3(M)));
        for (size_t p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            if (prim.type != cgltf_primitive_type_triangles)
                continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *tex = nullptr, *col = nullptr;
            for (size_t a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) tex = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0) col = at.data;
            }
            if (!pos)
                continue;
            const size_t matIndex = prim.material ? size_t(prim.material - data->materials) : size_t(-1);
            const float layer = matIndex < layerOf.size() ? float(layerOf[matIndex]) : -1.0f;
            const glm::vec3 tint = matIndex < tintOf.size() ? tintOf[matIndex] : glm::vec3(0.8f);

            const auto base = uint32_t(result.vertices.size());
            for (size_t v = 0; v < pos->count; ++v) {
                Vertex vx{};
                float f[4] = {};
                cgltf_accessor_read_float(pos, v, f, 3);
                vx.position = glm::vec3(M * glm::vec4(f[0], f[1], f[2], 1.0f)) * opt.scale;
                if (nrm) {
                    cgltf_accessor_read_float(nrm, v, f, 3);
                    vx.normal = glm::normalize(Mn * glm::vec3(f[0], f[1], f[2]));
                }
                if (tex) {
                    cgltf_accessor_read_float(tex, v, f, 2);
                    vx.uv = {f[0], f[1]};
                }
                vx.color = tint;
                if (col) {
                    // Baked shading (ambient occlusion) in the vertex colours multiplies the colour.
                    float c4[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    cgltf_accessor_read_float(col, v, c4, col->type == cgltf_type_vec4 ? 4 : 3);
                    vx.color *= glm::vec3(c4[0], c4[1], c4[2]);
                }
                vx.material = float(opt.material);
                vx.layer = layer;
                if (layer < 0.0f && !tex && matIndex < roughOf.size())
                    vx.uv = {roughOf[matIndex], 0.0f}; // untextured: the shaders read roughness from uv.x
                result.vertices.push_back(vx);
            }
            const size_t first = result.indices.size();
            if (prim.indices) {
                for (size_t i = 0; i < prim.indices->count; ++i)
                    result.indices.push_back(base + uint32_t(cgltf_accessor_read_index(prim.indices, i)));
            } else {
                for (size_t i = 0; i < pos->count; ++i)
                    result.indices.push_back(base + uint32_t(i));
            }
            // A mirrored node flips its triangles: turn them back.
            if (glm::determinant(glm::mat3(M)) < 0.0f)
                for (size_t i = first; i + 2 < result.indices.size(); i += 3)
                    std::swap(result.indices[i + 1], result.indices[i + 2]);
            if (!nrm) { // flat normals
                for (size_t i = first; i + 2 < result.indices.size(); i += 3) {
                    Vertex& a = result.vertices[result.indices[i]];
                    Vertex& b = result.vertices[result.indices[i + 1]];
                    Vertex& c = result.vertices[result.indices[i + 2]];
                    const glm::vec3 fn = glm::cross(b.position - a.position, c.position - a.position);
                    a.normal += fn;
                    b.normal += fn;
                    c.normal += fn;
                }
                for (uint32_t v = base; v < result.vertices.size(); ++v)
                    if (glm::length(result.vertices[v].normal) > 0.0f)
                        result.vertices[v].normal = glm::normalize(result.vertices[v].normal);
            }
        }
    }
    if (result.indices.empty())
        return fail("no triangles in it");

    for (const Vertex& v : result.vertices)
        result.bounds.include(v.position);
    glm::vec3 shift(0.0f);
    if (opt.groundAtZero)
        shift.y = -result.bounds.min.y;
    if (opt.centerXZ) {
        shift.x = -(result.bounds.min.x + result.bounds.max.x) * 0.5f;
        shift.z = -(result.bounds.min.z + result.bounds.max.z) * 0.5f;
    }
    if (shift != glm::vec3(0.0f)) {
        result.bounds = Bounds{};
        for (Vertex& v : result.vertices) {
            v.position += shift;
            result.bounds.include(v.position);
        }
    }
    out = std::move(result);
    return true;
}

} // namespace redline
