#include "redline/Mesh.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace redline {

namespace {
MeshUploader* g_uploader = nullptr;
}

UploadCounters g_uploads; // main thread only, like every Mesh

void setMeshUploader(MeshUploader* uploader) { g_uploader = uploader; }

UploadCounters takeUploadCounters()
{
    const UploadCounters c = g_uploads;
    g_uploads = {};
    return c;
}

void packVertices(const Vertex* in, size_t count, GpuVertex* out)
{
    for (size_t i = 0; i < count; ++i) {
        const Vertex& v = in[i];
        GpuVertex& g = out[i];
        g.position = v.position;
        // A zero or broken normal (a degenerate triangle's) would unpack as zero and
        // normalise to NaN in the shaders, which then spreads through the reflection
        // probe's mips as black blocks: point it up instead.
        const float len = glm::length(v.normal);
        const glm::vec3 n = std::isfinite(len) && len > 1e-6f ? v.normal / len : glm::vec3(0.0f, 1.0f, 0.0f);
        for (int k = 0; k < 3; ++k)
            g.normal[k] = int16_t(std::lround(std::clamp(n[k], -1.0f, 1.0f) * 32767.0f));
        const float own = ownWetness(v.material);
        g.normal[3] = own < 0.0f ? int16_t(0) : int16_t(std::lround((0.002f + 0.998f * own) * 32767.0f));
        for (int k = 0; k < 3; ++k)
            g.color[k] = glm::packHalf1x16(v.color[k]);
        g.color[3] = glm::packHalf1x16(1.0f);
        g.uv = v.uv;
        g.material = glm::packHalf1x16(float(int(v.material + 0.5f))); // the fraction went to normal.w
        g.layer = glm::packHalf1x16(v.layer);
    }
}

void Bounds::include(const glm::vec3& p)
{
    min = glm::min(min, p);
    max = glm::max(max, p);
}

void MeshData::rebase(const glm::vec3& newOrigin)
{
    const glm::vec3 shift = origin - newOrigin;
    for (Vertex& v : vertices)
        v.position += shift;
    origin = newOrigin;
}

Mesh::Mesh(const MeshData& data, MeshUsage usage)
    : m_indexCount(data.indices.size()), m_vertexCount(data.vertices.size()), m_bounds(data.bounds),
      m_origin(data.origin), m_skinned(!data.skin.empty() && data.skin.size() == data.vertices.size()),
      m_clusters(usage == MeshUsage::Static && !m_skinned ? data.clusters : ClusterSet{})
{
    if (!g_uploader)
        throw std::logic_error("Create the renderer before making meshes");
    if (!data.indices.empty()) {
        m_gpu = g_uploader->upload(data, usage);
        ++g_uploads.meshes;
        g_uploads.bytes += data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint32_t);
    }
}

void Mesh::updateVertices(const std::vector<Vertex>& vertices, const Bounds& bounds)
{
    if (m_gpu && vertices.size() == m_vertexCount)
        m_gpu->updateVertices(vertices.data(), vertices.size());
    m_bounds = bounds;
}

Mesh::~Mesh() = default;

} // namespace redline
