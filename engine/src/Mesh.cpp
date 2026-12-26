#include "redline/Mesh.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>
#include "redline/Parallel.h"
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <atomic>
#include <unordered_set>
#include "redline/Log.h"

namespace redline {

namespace {
MeshUploader* g_uploader = nullptr;
// Worker threads call prepare() under a shared lock; changing the uploader
// takes it exclusively, so it waits for them.
std::shared_mutex& uploaderLock()
{
    static std::shared_mutex m;
    return m;
}
}

UploadCounters g_uploads; // main thread only, like every Mesh

namespace {
std::mutex& liveLock()
{
    static std::mutex m;
    return m;
}
std::unordered_set<const Mesh*>& liveMeshes()
{
    static std::unordered_set<const Mesh*> s;
    return s;
}
std::atomic<uint64_t> g_drawnAfterFree{0};
void addLive(const Mesh* m)
{
    std::lock_guard<std::mutex> l(liveLock());
    liveMeshes().insert(m);
}
} // namespace

bool meshAlive(const Mesh* mesh)
{
    std::lock_guard<std::mutex> l(liveLock());
    return liveMeshes().count(mesh) != 0;
}

uint64_t meshesDrawnAfterFree() { return g_drawnAfterFree.load(); }

void noteMeshDrawnAfterFree()
{
    if (g_drawnAfterFree.fetch_add(1) == 0)
        log::error("A mesh was drawn after it had been destroyed (a pointer kept past its life): the draw was skipped. "
                   "Report this with redline.log.");
}

void setMeshUploader(MeshUploader* uploader)
{
    std::unique_lock lock(uploaderLock());
    g_uploader = uploader;
}

std::unique_ptr<PreparedUpload> prepareMeshUpload(const MeshData& data)
{
    if (data.indices.empty())
        return nullptr;
    std::shared_lock lock(uploaderLock());
    return g_uploader ? g_uploader->prepare(data) : nullptr;
}

void flushMeshUploads()
{
    if (g_uploader)
        g_uploader->flushPrepared();
}

void packVerticesParallel(const Vertex* in, size_t count, GpuVertex* out)
{
    parallelFor(count, 4096, [&](size_t begin, size_t end, size_t) { packVertices(in + begin, end - begin, out + begin); });
}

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
        const float len = glm::length(v.normal);
        const glm::vec3 n = len > 1e-12f ? v.normal / len : v.normal;
        for (int k = 0; k < 3; ++k)
            g.normal[k] = int16_t(std::lround(std::clamp(n[k], -1.0f, 1.0f) * 32767.0f));
        const float own = ownWetness(v.material);
        g.normal[3] = own < 0.0f ? int16_t(0) : int16_t(std::lround((0.002f + 0.998f * own) * 32767.0f));
        for (int k = 0; k < 3; ++k)
            g.color[k] = glm::packHalf1x16(v.color[k]);
        g.color[3] = glm::packHalf1x16(skinDetailColourW(v.material)); // skin detail (HF1), else 1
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
    addLive(this);
    if (!g_uploader)
        throw std::logic_error("Create the renderer before making meshes");
    if (!data.indices.empty()) {
        m_gpu = g_uploader->upload(data, usage);
        ++g_uploads.meshes;
        g_uploads.bytes += data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint32_t);
    }
}

Mesh::Mesh(const MeshData& data, std::unique_ptr<PreparedUpload> prepared)
    : m_indexCount(data.indices.size()), m_vertexCount(data.vertices.size()), m_bounds(data.bounds),
      m_origin(data.origin), m_skinned(!data.skin.empty() && data.skin.size() == data.vertices.size()),
      m_clusters(!m_skinned ? data.clusters : ClusterSet{})
{
    addLive(this);
    if (!g_uploader)
        throw std::logic_error("Create the renderer before making meshes");
    if (data.indices.empty())
        return;
    if (prepared)
        m_gpu = g_uploader->finish(std::move(prepared));
    if (!m_gpu)
        m_gpu = g_uploader->upload(data, MeshUsage::Static);
    ++g_uploads.meshes;
    g_uploads.bytes += data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint32_t);
}

void Mesh::updateVertices(const std::vector<Vertex>& vertices, const Bounds& bounds)
{
    if (m_gpu && vertices.size() == m_vertexCount)
        m_gpu->updateVertices(vertices.data(), vertices.size());
    m_bounds = bounds;
}

void Mesh::updatePackedVertices(const std::vector<GpuVertex>& vertices, const Bounds& bounds)
{
    if (m_gpu && vertices.size() == m_vertexCount)
        m_gpu->updatePacked(vertices.data(), vertices.size());
    m_bounds = bounds;
}

void Mesh::trackMotion()
{
    m_tracksMotion = true;
    if (m_gpu)
        m_gpu->trackMotion();
}

Mesh::~Mesh()
{
    std::lock_guard<std::mutex> l(liveLock());
    liveMeshes().erase(this);
}

} // namespace redline
