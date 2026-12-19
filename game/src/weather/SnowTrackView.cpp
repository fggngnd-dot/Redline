#include "weather/SnowTrackView.h"

namespace sandbox::weather {

void SnowTrackView::draw(const SnowTracks& tracks, int layer, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (layer < 0)
        return;
    if (!m_mesh) {
        // One dynamic mesh, every quad two triangles; unused quads collapse to a point.
        redline::MeshData data;
        data.vertices.resize(kMaxQuads * 4);
        data.indices.reserve(kMaxQuads * 6);
        for (uint32_t q = 0; q < kMaxQuads; ++q) {
            const uint32_t b = q * 4;
            data.indices.insert(data.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
        }
        for (redline::Vertex& v : data.vertices) {
            v.material = float(redline::Material::Decal);
            v.layer = float(layer);
        }
        data.bounds.include(glm::vec3(-1.0f));
        data.bounds.include(glm::vec3(1.0f));
        m_mesh = std::make_unique<redline::Mesh>(data, redline::MeshUsage::Dynamic);
    }
    if (tracks.count() == 0 && m_quads == 0)
        return;
    // Rebuild when the marks changed, or the camera went far enough that the
    // ring of drawn marks (and float precision round the origin) needs moving.
    const glm::vec2 moved(viewPos.x - m_origin.x, viewPos.z - m_origin.z);
    if (tracks.version() != m_version || glm::length(moved) > 15.0f) {
        m_origin = viewPos;
        m_version = tracks.version();
        redline::Bounds bounds;
        m_quads = buildTrackQuads(tracks, m_origin, kRange, layer, m_verts, kMaxQuads, bounds);
        if (m_quads == 0) {
            bounds.include(glm::vec3(-1.0f));
            bounds.include(glm::vec3(1.0f));
        }
        m_mesh->updateVertices(m_verts, bounds);
    }
    if (m_quads > 0)
        out.push_back({m_mesh.get(), glm::mat3(1.0f), m_origin});
}

} // namespace sandbox::weather
