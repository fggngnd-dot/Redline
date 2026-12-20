#include "weather/FloodView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sandbox::weather {

using redline::Material;
using redline::MeshBuilder;

namespace {
constexpr int kV = FloodField::kN + 1; // corners across
}

FloodView::FloodView() = default;
FloodView::~FloodView() = default;

void FloodView::update(const FloodField& flood, float dt)
{
    m_since += dt;
    if (!flood.active()) {
        m_wetCorners = 0;
        return;
    }
    if (!m_sheet) {
        // The sheet: one quad per cell, its corners moved every rebuild (the triangles stay).
        redline::MeshData data;
        data.vertices.resize(size_t(kV) * kV);
        for (int z = 0; z < kV; ++z)
            for (int x = 0; x < kV; ++x) {
                redline::Vertex& v = data.vertices[size_t(z) * kV + x];
                v.position = glm::vec3(float(x) * FloodField::kCell, -50.0f, float(z) * FloodField::kCell);
                v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                v.color = glm::vec3(0.3f, 0.0f, 0.0f);
                v.material = float(Material::Water);
            }
        data.indices.reserve(size_t(FloodField::kN) * FloodField::kN * 6);
        for (int z = 0; z < FloodField::kN; ++z)
            for (int x = 0; x < FloodField::kN; ++x) {
                const uint32_t a = uint32_t(z * kV + x), b = a + 1, c = a + uint32_t(kV), d = c + 1;
                data.indices.insert(data.indices.end(), {a, c, b, b, c, d});
            }
        data.bounds.min = glm::vec3(0.0f, -50.0f, 0.0f);
        data.bounds.max = glm::vec3(FloodField::kN * FloodField::kCell, -49.0f, FloodField::kN * FloodField::kCell);
        m_verts = data.vertices;
        m_sheet = std::make_unique<redline::Mesh>(data, redline::MeshUsage::Dynamic);
        MeshBuilder mb; // a manhole lid: cast iron, 64 cm across
        mb.cylinder(glm::vec3(0.0f), 0.32f, 0.035f, {0.10f, 0.095f, 0.09f}, Material::Metal, 16);
        m_lid = std::make_unique<redline::Mesh>(mb.data());
    }
    if (flood.version() == m_version && flood.origin() == m_origin)
        return;
    if (m_since < 1.0f / 15.0f && flood.origin() == m_origin)
        return;
    m_since = 0.0f;
    m_version = flood.version();
    m_origin = flood.origin();
    const int n = FloodField::kN;
    glm::vec3 lo(1e9f), hi(-1e9f);
    int wet = 0;
    for (int z = 0; z < kV; ++z)
        for (int x = 0; x < kV; ++x) {
            float level = 0.0f, depth = 0.0f, silt = 0.0f, lowBed = 1e9f;
            glm::vec2 flow(0.0f);
            int k = 0;
            for (int dz = -1; dz <= 0; ++dz)
                for (int dx = -1; dx <= 0; ++dx) {
                    const int cx = x + dx, cz = z + dz;
                    if (cx < 0 || cz < 0 || cx >= n || cz >= n)
                        continue;
                    lowBed = std::min(lowBed, flood.bed(cx, cz));
                    const float h = flood.depth(cx, cz);
                    if (h <= FloodField::kShow || flood.kind(cx, cz) == FloodBed::Lake)
                        continue;
                    level += flood.bed(cx, cz) + h;
                    depth += h;
                    silt += flood.silt(cx, cz);
                    flow += flood.velocity(cx, cz);
                    ++k;
                }
            redline::Vertex& v = m_verts[size_t(z) * kV + x];
            if (k == 0) {
                // Dry: tucked away under the ground.
                v.position.y = (lowBed < 1e8f ? lowBed : 0.0f) - 0.6f;
                v.color = glm::vec3(0.3f, 0.0f, 0.0f);
                v.uv = glm::vec2(0.0f);
                continue;
            }
            const float inv = 1.0f / float(k);
            v.position.y = level * inv;
            v.color = glm::vec3(silt * inv, std::min(depth * inv, 1.0f), 0.0f);
            v.uv = flow * inv;
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
            ++wet;
        }
    m_wetCorners = wet;
    if (wet == 0)
        return;
    m_bounds.min = lo - glm::vec3(0.0f, 0.7f, 0.0f);
    m_bounds.max = hi + glm::vec3(0.0f, 0.1f, 0.0f);
    m_sheet->updateVertices(m_verts, m_bounds);
}

void FloodView::draw(const FloodField& flood, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (!flood.active() || !m_sheet || m_wetCorners == 0 || flood.origin() != m_origin)
        return;
    redline::MeshInstance sheet{m_sheet.get(), glm::mat3(1.0f), glm::vec3(m_origin.x, 0.0f, m_origin.y), glm::vec4(0.0f, 0.0f, 0.0f, 16384.0f)};
    out.push_back(sheet);
    if (std::getenv("REDLINE_FLOOD_LOG")) {
        static int k = 0;
        if (++k % 10 == 0) {
            const redline::Bounds b = sheet.worldBounds();
            std::printf("[flood] sheet %d corners, world box %.1f %.2f %.1f .. %.1f %.2f %.1f\n", m_wetCorners, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
            const int cx = int((viewPos.x - m_origin.x) / FloodField::kCell), cz = int((viewPos.z - m_origin.y) / FloodField::kCell);
            for (int dz = -2; dz <= 2; dz += 2)
                if (cx >= 0 && cz + dz >= 0 && cx < FloodField::kN && cz + dz < FloodField::kN) {
                    const redline::Vertex& v = m_verts[size_t(cz + dz) * (FloodField::kN + 1) + cx];
                    std::printf("[flood]   corner %d %d y %.3f depth %.3f bed %.3f kind %d\n", cx, cz + dz, v.position.y, v.color.g,
                                flood.bed(cx, cz + dz), int(flood.kind(cx, cz + dz)));
                }
        }
    }
    // Lids lifted off the surcharged manholes, lying tipped beside the hole.
    for (const FloodGeyser& g : flood.geysers()) {
        if (glm::distance(glm::vec2(viewPos.x, viewPos.z), g.at) > 160.0f)
            continue;
        const float a = float(g.key & 1023u) / 1023.0f * 6.2831853f;
        const glm::vec2 side(std::cos(a), std::sin(a));
        const glm::vec2 p = g.at + side * 0.75f;
        const float y = flood.levelAt(p) - flood.depthAt(p);
        const float tilt = 0.12f;
        const glm::mat3 rot = glm::mat3(glm::vec3(std::cos(tilt), std::sin(tilt), 0.0f), glm::vec3(-std::sin(tilt), std::cos(tilt), 0.0f),
                                        glm::vec3(0.0f, 0.0f, 1.0f));
        out.push_back({m_lid.get(), rot, glm::vec3(p.x, y + 0.01f, p.y)});
    }
}

} // namespace sandbox::weather
