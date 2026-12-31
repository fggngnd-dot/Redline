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
#include <unordered_map>
#include <unordered_set>
#include "redline/Profiler.h"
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
// Every live mesh, with the section of the frame it was made in; and the last few thousand freed ones, with
// where they were made and freed (so a draw of a freed one can say whose it was).
struct MeshOrigin {
    const char* made = "";
    const char* freed = "";
    size_t indices = 0;
};
std::unordered_map<const Mesh*, MeshOrigin>& liveMeshes()
{
    static std::unordered_map<const Mesh*, MeshOrigin> s;
    return s;
}
std::unordered_map<const Mesh*, MeshOrigin>& freedMeshes()
{
    static std::unordered_map<const Mesh*, MeshOrigin> s;
    return s;
}
std::atomic<uint64_t> g_drawnAfterFree{0};
void addLive(const Mesh* m, size_t indices)
{
    std::lock_guard<std::mutex> l(liveLock());
    liveMeshes()[m] = {profile::Scope::openName(), "", indices};
    freedMeshes().erase(m);
}
} // namespace

bool meshAlive(const Mesh* mesh)
{
    std::lock_guard<std::mutex> l(liveLock());
    return liveMeshes().count(mesh) != 0;
}

uint64_t meshesDrawnAfterFree() { return g_drawnAfterFree.load(); }

void noteMeshDrawnAfterFree(const Mesh* mesh)
{
    const uint64_t n = g_drawnAfterFree.fetch_add(1);
    if (n == 0)
        log::error("A mesh was drawn after it had been destroyed (a pointer kept past its life): the draw was skipped. "
                   "Report this with redline.log.");
    if (n < 12 && mesh) {
        std::lock_guard<std::mutex> l(liveLock());
        auto it = freedMeshes().find(mesh);
        if (it != freedMeshes().end())
            log::error("  the freed mesh (" + std::to_string(it->second.indices / 3) + " triangles) was made in \"" +
                       it->second.made + "\" and freed in \"" + it->second.freed + "\"");
        else
            log::error("  the freed mesh is not among the recently freed ones");
    }
}

void setMeshUploader(MeshUploader* uploader)
{
    {
        std::unique_lock lock(uploaderLock());
        g_uploader = uploader;
    }
    if (!uploader)
        releaseFreedMeshes(true);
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
    addLive(this, data.indices.size());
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
    addLive(this, data.indices.size());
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

namespace {
struct HeldMesh {
    void* memory;
    uint64_t frame; // the frame count when it was freed
};
std::vector<HeldMesh>& heldMeshes()
{
    static std::vector<HeldMesh> v;
    return v;
}
uint64_t g_meshFrames = 0;
} // namespace

void* Mesh::operator new(std::size_t size)
{
    return ::operator new(size);
}

void Mesh::operator delete(void* p) noexcept
{
    if (!p)
        return;
    std::lock_guard<std::mutex> l(liveLock());
    heldMeshes().push_back({p, g_meshFrames});
}

void releaseFreedMeshes(bool all)
{
    std::vector<void*> release;
    {
        std::lock_guard<std::mutex> l(liveLock());
        ++g_meshFrames;
        auto& held = heldMeshes();
        size_t keep = 0;
        for (const HeldMesh& h : held) {
            // Freed during frame N (count N): kept through the end of frame N and N+1.
            if (all || h.frame + 2 <= g_meshFrames)
                release.push_back(h.memory);
            else
                held[keep++] = h;
        }
        held.resize(keep);
        if (all)
            freedMeshes().clear();
    }
    for (void* p : release)
        ::operator delete(p);
}

Mesh::~Mesh()
{
    // Whatever still holds a stale pointer reads no geometry (the GPU buffers themselves are retired by the
    // renderer once the frames in flight are done with them).
    m_gpu.reset();
    std::lock_guard<std::mutex> l(liveLock());
    auto it = liveMeshes().find(this);
    if (it == liveMeshes().end())
        return;
    MeshOrigin o = it->second;
    o.freed = profile::Scope::openName();
    liveMeshes().erase(it);
    auto& freed = freedMeshes();
    if (freed.size() > 8192)
        freed.clear();
    freed[this] = o;
}

} // namespace redline
