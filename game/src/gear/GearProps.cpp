#include "gear/GearProps.h"

#include <redline/MeshBuilder.h>

// cgltf's code is compiled into the engine (engine/src/Model.cpp); only the declarations here.
#include "../../../engine/third_party/cgltf.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>

namespace sandbox::gear {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

namespace {

float linearToSrgb(float c)
{
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

bool startsWith(const char* s, const char* prefix)
{
    return s && std::strncmp(s, prefix, std::strlen(prefix)) == 0;
}

// The real size of each item when the kit is missing (a box so the game still shows something).
MeshData standIn(GearId id)
{
    redline::MeshBuilder mb;
    const GearInfo& g = gearInfo(id);
    // A rough box from the item's volume: long things are long.
    glm::vec3 half(0.03f, 0.03f, 0.06f);
    switch (id) {
    case GearId::PryBar: half = {0.012f, 0.012f, 0.45f}; break;
    case GearId::FishingRod: half = {0.006f, 0.006f, 1.0f}; break;
    case GearId::MetalDetector: half = {0.02f, 0.02f, 0.6f}; break;
    case GearId::Duffel: half = {0.35f, 0.17f, 0.17f}; break;
    case GearId::JerryCan: half = {0.08f, 0.23f, 0.17f}; break;
    case GearId::Laptop: half = {0.16f, 0.02f, 0.12f}; break;
    default: half = glm::vec3(std::cbrt(std::max(g.volumeL, 0.05f) * 0.001f) * 0.5f); break;
    }
    mb.box(-half, half, {0.12f, 0.12f, 0.13f}, Material::Plain, false);
    return mb.data();
}

} // namespace

bool GearProps::loadKit(const std::string& path, std::unordered_map<std::string, MeshData>& out, std::string* error)
{
    auto fail = [&](const char* why) {
        if (error)
            *error = why;
        return false;
    };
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

    for (size_t n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh || !node.name)
            continue;
        float world[16];
        cgltf_node_transform_world(&node, world);
        const glm::mat4 M = glm::make_mat4(world);
        const glm::mat3 Mn = glm::transpose(glm::inverse(glm::mat3(M)));
        MeshData md;
        for (size_t p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            if (prim.type != cgltf_primitive_type_triangles)
                continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *col = nullptr;
            for (size_t a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position)
                    pos = at.data;
                else if (at.type == cgltf_attribute_type_normal)
                    nrm = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0)
                    col = at.data;
            }
            if (!pos)
                continue;
            // The part's material: its name says what it's made of (make_gear_kit.py's palette).
            const cgltf_material* mat = prim.material;
            glm::vec3 colour(0.5f);
            float rough = 0.5f, metal = 0.0f;
            bool emissive = false;
            const char* name = mat && mat->name ? mat->name : "";
            if (mat && mat->has_pbr_metallic_roughness) {
                const float* c = mat->pbr_metallic_roughness.base_color_factor;
                colour = {linearToSrgb(c[0]), linearToSrgb(c[1]), linearToSrgb(c[2])};
                rough = mat->pbr_metallic_roughness.roughness_factor;
                metal = mat->pbr_metallic_roughness.metallic_factor;
            }
            if (mat)
                emissive = mat->emissive_factor[0] + mat->emissive_factor[1] + mat->emissive_factor[2] > 0.0f ||
                           mat->has_emissive_strength;
            Material shade = Material::Plain;
            glm::vec2 uv(0.0f);
            if (metal > 0.5f) {
                shade = Material::Metal;
                uv.x = std::max(rough, 0.05f);
            } else if (startsWith(name, "glass")) {
                shade = Material::CarGlass;
            } else if (startsWith(name, "led") || emissive) {
                shade = Material::Emissive;
            }
            const auto base = uint32_t(md.vertices.size());
            for (size_t v = 0; v < pos->count; ++v) {
                Vertex vx{};
                float f[4] = {0.0f, 0.0f, 0.0f, 1.0f};
                cgltf_accessor_read_float(pos, v, f, 3);
                vx.position = glm::vec3(M * glm::vec4(f[0], f[1], f[2], 1.0f));
                if (nrm) {
                    cgltf_accessor_read_float(nrm, v, f, 3);
                    vx.normal = glm::normalize(Mn * glm::vec3(f[0], f[1], f[2]));
                }
                float ao = 1.0f;
                if (col && shade != Material::Emissive) {
                    float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    cgltf_accessor_read_float(col, v, c, col->type == cgltf_type_vec4 ? 4 : 3);
                    // Baked occlusion (linear): darken the crevices, never quite to black.
                    ao = 0.25f + 0.75f * std::clamp((c[0] + c[1] + c[2]) / 3.0f, 0.0f, 1.0f);
                }
                vx.color = colour * ao;
                vx.material = float(shade);
                vx.uv = uv;
                vx.layer = -1.0f;
                md.vertices.push_back(vx);
            }
            if (prim.indices) {
                for (size_t i = 0; i < prim.indices->count; ++i)
                    md.indices.push_back(base + uint32_t(cgltf_accessor_read_index(prim.indices, i)));
            } else {
                for (size_t i = 0; i < pos->count; ++i)
                    md.indices.push_back(base + uint32_t(i));
            }
        }
        if (md.indices.empty())
            continue;
        for (const Vertex& v : md.vertices)
            md.bounds.include(v.position);
        out[node.name] = std::move(md);
    }
    if (out.empty())
        return fail("no meshes in it");
    return true;
}

bool GearProps::build(const std::string& path)
{
    std::unordered_map<std::string, MeshData> kit;
    m_loaded = loadKit(path, kit);
    for (auto& [name, md] : kit)
        m_meshes[name] = std::make_unique<redline::Mesh>(md);
    for (int i = 0; i < kGearCount; ++i) {
        const std::string node = gearInfo(GearId(i)).node;
        if (!m_meshes.count(node))
            m_meshes[node] = std::make_unique<redline::Mesh>(standIn(GearId(i)));
    }
    return m_loaded;
}

const redline::Mesh* GearProps::mesh(const std::string& node) const
{
    auto it = m_meshes.find(node);
    return it == m_meshes.end() ? nullptr : it->second.get();
}

} // namespace sandbox::gear
