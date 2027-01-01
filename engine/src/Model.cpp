#include "redline/Model.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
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

namespace {

// Reads the file once; `part(nodeName)` says which part each node goes in
// (-1 = left out). Fills one MeshData per part.
bool loadParts(const std::string& path, TextureLibrary& textures, std::vector<MeshData>& parts, size_t partCount,
               const std::function<int(const std::string&)>& part, const ModelLoadOptions& opt, std::string* error)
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
    std::vector<float> glowOf(data->materials_count, 1.0f);
    std::vector<Material> shadingOf(data->materials_count, opt.material);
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
            const float *e = mat.emissive_factor, plain = std::max({c[0], c[1], c[2]});
            if (d.albedo.empty() && plain > 1e-4f)
                glowOf[m] = std::clamp(std::max({e[0], e[1], e[2]}) / plain, 1.0f, 12.0f);
            if (d.albedo.empty()) { // colour only: keep it in the vertices
                d.flatColor = glm::vec3(1.0f);
            }
        }
        d.normal = imagePath(dir, mat.normal_texture);
        if (mat.normal_texture.texture)
            d.normalStrength = mat.normal_texture.scale;
        if (mat.name)
            if (const auto tint = opt.tints.find(mat.name); tint != opt.tints.end())
                tintOf[m] = tint->second;
        if (mat.name)
            if (const auto s = opt.materials.find(mat.name); s != opt.materials.end())
                shadingOf[m] = s->second;
        if (opt.shareTexturesByImage && !d.albedo.empty()) {
            const auto plain = [](const std::string& f) {
                return std::filesystem::path(reinterpret_cast<const char8_t*>(f.c_str())).lexically_normal().generic_string();
            };
            d.name = "images:" + plain(d.albedo) + "|" + plain(d.normal) + "|" + plain(d.arm);
        }
        // No textures at all: no layer needed, the vertex colour does it.
        if (!d.albedo.empty() || !d.normal.empty() || !d.arm.empty())
            layerOf[m] = textures.add(d);
    }

    parts.assign(partCount, MeshData{});
    for (size_t n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh)
            continue;
        const int which = part(node.name ? node.name : "");
        if (which < 0 || size_t(which) >= partCount)
            continue;
        MeshData& result = parts[size_t(which)];
        float world[16];
        cgltf_node_transform_world(&node, world);
        const glm::mat4 M = glm::make_mat4(world);
        const glm::mat3 Mn = glm::transpose(glm::inverse(glm::mat3(M)));
        for (size_t p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            if (prim.type != cgltf_primitive_type_triangles)
                continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *tex = nullptr, *occ = nullptr;
            for (size_t a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) tex = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0 && opt.vertexOcclusion) occ = at.data;
            }
            if (!pos)
                continue;
            const size_t matIndex = prim.material ? size_t(prim.material - data->materials) : size_t(-1);
            const float layer = matIndex < layerOf.size() ? float(layerOf[matIndex]) : -1.0f;
            const glm::vec3 tint = matIndex < tintOf.size() ? tintOf[matIndex] : glm::vec3(0.8f);

            if (matIndex < glowOf.size())
                result.glow = std::max(result.glow, glowOf[matIndex]);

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
                if (occ) { // as strong as the ARM map's occlusion in the shader
                    float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    cgltf_accessor_read_float(occ, v, c, 4);
                    const float ao = 1.0f + (std::clamp(c[0], 0.0f, 1.0f) - 1.0f) * 0.8f;
                    vx.color = tint * linearToSrgb(ao); // (colours are near enough a power curve for this to be a linear multiply)
                }
                vx.material = float(prim.material ? shadingOf[size_t(prim.material - data->materials)] : opt.material);
                vx.layer = layer;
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
    bool any = false;
    for (MeshData& result : parts) {
        if (result.indices.empty())
            continue;
        any = true;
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
    }
    if (!any)
        return fail("no triangles in it");
    return true;
}

} // namespace

bool loadGltfModel(const std::string& path, TextureLibrary& textures, MeshData& out, const ModelLoadOptions& opt,
                   std::string* error)
{
    std::vector<MeshData> parts;
    auto pick = [&](const std::string& name) {
        return opt.nodes.empty() || std::find(opt.nodes.begin(), opt.nodes.end(), name) != opt.nodes.end() ? 0 : -1;
    };
    if (!loadParts(path, textures, parts, 1, pick, opt, error))
        return false;
    out = std::move(parts[0]);
    return true;
}

bool loadGltfParts(const std::string& path, TextureLibrary& textures, std::vector<std::string>& names,
                   std::vector<MeshData>& out, const ModelLoadOptions& opt, std::string* error)
{
    // Every node with a mesh is its own part, in file order (names may repeat: then they share one).
    names.clear();
    {
        cgltf_options options{};
        cgltf_data* data = nullptr;
        if (fileExists(path) && cgltf_parse_file(&options, path.c_str(), &data) == cgltf_result_success) {
            for (size_t n = 0; n < data->nodes_count; ++n)
                if (data->nodes[n].mesh) {
                    const std::string name = data->nodes[n].name ? data->nodes[n].name : "";
                    if (std::find(names.begin(), names.end(), name) == names.end())
                        names.push_back(name);
                }
            cgltf_free(data);
        }
    }
    auto pick = [&](const std::string& name) {
        const auto it = std::find(names.begin(), names.end(), name);
        return it == names.end() ? -1 : int(it - names.begin());
    };
    return loadParts(path, textures, out, names.size(), pick, opt, error);
}

bool gltfNodeBounds(const std::string& path, std::vector<std::string>& names, std::vector<Bounds>& out)
{
    names.clear();
    out.clear();
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (!fileExists(path) || cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success)
        return false;
    for (size_t n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh)
            continue;
        float world[16];
        cgltf_node_transform_world(&node, world);
        const glm::mat4 M = glm::make_mat4(world);
        Bounds b;
        bool any = false;
        for (size_t p = 0; p < node.mesh->primitives_count; ++p)
            for (size_t a = 0; a < node.mesh->primitives[p].attributes_count; ++a) {
                const cgltf_attribute& at = node.mesh->primitives[p].attributes[a];
                if (at.type != cgltf_attribute_type_position || !at.data->has_min || !at.data->has_max)
                    continue;
                for (int c = 0; c < 8; ++c) {
                    const glm::vec4 corner(c & 1 ? at.data->max[0] : at.data->min[0], c & 2 ? at.data->max[1] : at.data->min[1],
                                           c & 4 ? at.data->max[2] : at.data->min[2], 1.0f);
                    b.include(glm::vec3(M * corner));
                }
                any = true;
            }
        if (any) {
            names.push_back(node.name ? node.name : "");
            out.push_back(b);
        }
    }
    cgltf_free(data);
    return true;
}

} // namespace redline
