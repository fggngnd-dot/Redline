#include "redline/Mesh.h"
#include <glm/common.hpp>
#include <stdexcept>

namespace redline {

namespace {
MeshUploader* g_uploader = nullptr;
}

void setMeshUploader(MeshUploader* uploader) { g_uploader = uploader; }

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
      m_origin(data.origin), m_skinned(!data.skin.empty() && data.skin.size() == data.vertices.size())
{
    if (!g_uploader)
        throw std::logic_error("Create the renderer before making meshes");
    if (!data.indices.empty())
        m_gpu = g_uploader->upload(data, usage);
}

void Mesh::updateVertices(const std::vector<Vertex>& vertices, const Bounds& bounds)
{
    if (m_gpu && vertices.size() == m_vertexCount)
        m_gpu->updateVertices(vertices.data(), vertices.size());
    m_bounds = bounds;
}

Mesh::~Mesh() = default;

} // namespace redline
