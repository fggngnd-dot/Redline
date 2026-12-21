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
constexpr float kSheet = 0.04f;        // m: the least water drawn as a sheet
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
                    // Under ~4 cm the road's own wet shading (its film and puddles) shows it better.
                    // River and lake cells show only where they stand raised (SD5: backed up
                    // behind an ice jam): the river's own surface is drawn by the water.
                    if (h <= kSheet || (flood.kind(cx, cz) == FloodBed::Lake && flood.riseAt(cx, cz) < 0.15f))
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

void FloodView::draw(const FloodField& flood, const std::vector<StormDamage::Mess>& messes, const glm::vec3& viewPos,
                     std::vector<redline::MeshInstance>& out)
{
    if (!m_lid) {
        MeshBuilder mb; // a manhole lid: cast iron, 64 cm across
        mb.cylinder(glm::vec3(0.0f), 0.32f, 0.035f, {0.10f, 0.095f, 0.09f}, Material::Metal, 16);
        m_lid = std::make_unique<redline::Mesh>(mb.data());
        MeshBuilder hb; // the open hole: a black disc on the road
        hb.cylinder(glm::vec3(0.0f), 0.3f, 0.006f, {0.01f, 0.01f, 0.01f}, Material::Plain, 16, false, true);
        m_hole = std::make_unique<redline::Mesh>(hb.data());
    }
    // Lids thrown off (by a surging manhole now, or still lying there since): tipped against
    // the kerb side of the hole, the hole open beside it.
    const auto lid = [&](glm::vec2 at, float ground, uint32_t key, bool surging) {
        if (glm::distance(glm::vec2(viewPos.x, viewPos.z), at) > 160.0f)
            return;
        const float a = float(key & 1023u) / 1023.0f * 6.2831853f;
        const glm::vec2 side(std::cos(a), std::sin(a));
        const glm::vec2 p = at + side * 0.75f;
        const float tilt = 0.12f;
        const glm::mat3 yawM(glm::vec3(std::cos(a), 0.0f, -std::sin(a)), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(std::sin(a), 0.0f, std::cos(a)));
        const glm::mat3 tip(glm::vec3(std::cos(tilt), std::sin(tilt), 0.0f), glm::vec3(-std::sin(tilt), std::cos(tilt), 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        out.push_back({m_lid.get(), yawM * tip, glm::vec3(p.x, ground + 0.02f, p.y)});
        if (!surging)
            out.push_back({m_hole.get(), glm::mat3(1.0f), glm::vec3(at.x, ground + 0.002f, at.y)});
    };
    std::vector<uint32_t> done;
    for (const FloodGeyser& g : flood.geysers()) {
        lid(g.at, flood.levelAt(g.at) - flood.depthAt(g.at), g.key, true);
        done.push_back(g.key);
    }
    for (const StormDamage::Mess& m : messes)
        if (m.kind == StormDamage::Mess::Kind::ManholeOpen && std::find(done.begin(), done.end(), m.key) == done.end())
            lid({m.at.x, m.at.z}, m.at.y, m.key, false);

    if (!flood.active() || !m_sheet || m_wetCorners == 0 || flood.origin() != m_origin)
        return;
    redline::MeshInstance sheet{m_sheet.get(), glm::mat3(1.0f), glm::vec3(m_origin.x, 0.0f, m_origin.y), glm::vec4(0.0f, 0.0f, 0.0f, 16384.0f)};
    out.push_back(sheet);
}

} // namespace sandbox::weather
