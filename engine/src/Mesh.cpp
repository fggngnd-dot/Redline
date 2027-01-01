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
    const char* kind = "";
    size_t bytes = 0;
};
thread_local const char* t_kind = nullptr;
std::atomic<const char*> g_defaultKind{"other"};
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
void addLive(const Mesh* m, size_t indices, size_t bytes)
{
    const char* made = profile::Scope::openName();
    const char* kind = t_kind ? t_kind : (made && *made) ? made : g_defaultKind.load();
    std::lock_guard<std::mutex> l(liveLock());
    liveMeshes()[m] = {made, "", indices, kind, bytes};
    freedMeshes().erase(m);
}
// What the card holds for a mesh: packed vertices (plus the skin's weights and bones), indices, clusters.
size_t gpuBytesOf(const MeshData& data)
{
    const bool skinned = !data.skin.empty() && data.skin.size() == data.vertices.size();
    return data.vertices.size() * (sizeof(GpuVertex) + (skinned ? 24 : 0)) + data.indices.size() * sizeof(uint32_t) +
           data.clusters.clusters.size() * 80;
}
} // namespace

MeshKind::MeshKind(const char* kind) : m_previous(t_kind) { t_kind = kind; }
MeshKind::~MeshKind() { t_kind = m_previous; }

void setDefaultMeshKind(const char* kind) { g_defaultKind = kind ? kind : "other"; }

const char* internKind(const std::string& kind)
{
    static std::mutex m;
    static std::unordered_set<std::string> names;
    std::lock_guard<std::mutex> l(m);
    return names.insert(kind).first->c_str();
}

std::vector<MeshKindBytes> meshBytesByKind()
{
    std::unordered_map<const char*, MeshKindBytes> sums;
    {
        std::lock_guard<std::mutex> l(liveLock());
        for (const auto& [mesh, o] : liveMeshes()) {
            MeshKindBytes& k = sums.try_emplace(o.kind, MeshKindBytes{o.kind, 0, 0}).first->second;
            k.bytes += o.bytes;
            ++k.meshes;
        }
    }
    // Same name from two pointers (a literal in two places): one line.
    std::unordered_map<std::string, MeshKindBytes> byName;
    for (const auto& [p, k] : sums) {
        MeshKindBytes& n = byName.try_emplace(k.kind, MeshKindBytes{k.kind, 0, 0}).first->second;
        n.bytes += k.bytes;
        n.meshes += k.meshes;
    }
    std::vector<MeshKindBytes> out;
    for (const auto& [name, k] : byName)
        out.push_back(k);
    std::sort(out.begin(), out.end(), [](const MeshKindBytes& a, const MeshKindBytes& b) { return a.bytes > b.bytes; });
    return out;
}

size_t liveMeshBytes()
{
    std::lock_guard<std::mutex> l(liveLock());
    size_t n = 0;
    for (const auto& [mesh, o] : liveMeshes())
        n += o.bytes;
    return n;
}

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
    std::unique_ptr<PreparedUpload> p = g_uploader ? g_uploader->prepare(data) : nullptr;
    if (p) {
        p->layerDensity = layerDensities(data);
        p->hasLayerDensity = true;
    }
    return p;
}

std::vector<LayerDensity> layerDensities(const MeshData& data)
{
    // Per layer: the area-weighted mean and the largest texture-coordinates-per-metre of its triangles. The high
    // end counts (the finest part decides when the top mip shows), held to 4x the mean so a sliver can't claim
    // the whole mesh. Materials whose texture is laid in world (or the model's own) metres rather than by uv
    // count 1: the ground's three sets, rock, a car cabin's trim (uv carries codes there).
    struct Acc { double area = 0, weighted = 0; float max = 0; glm::vec3 lo{1e30f}, hi{-1e30f}; };
    std::vector<std::pair<int, Acc>> acc;
    const glm::vec3* tri = nullptr;
    auto add = [&](int layer, double area, float d) {
        if (layer < 0 || layer > 65535)
            return;
        Acc* a = nullptr;
        for (auto& [l, x] : acc)
            if (l == layer)
                a = &x;
        if (!a) {
            acc.push_back({layer, Acc{}});
            a = &acc.back().second;
        }
        a->area += area;
        a->weighted += area * d;
        a->max = std::max(a->max, d);
        for (int k = 0; k < 3; ++k) {
            a->lo = glm::min(a->lo, tri[k]);
            a->hi = glm::max(a->hi, tri[k]);
        }
    };
    const auto& v = data.vertices;
    for (size_t i = 0; i + 2 < data.indices.size(); i += 3) {
        const Vertex& a = v[data.indices[i]];
        if (a.layer < -0.5f)
            continue;
        const Vertex& b = v[data.indices[i + 1]];
        const Vertex& c = v[data.indices[i + 2]];
        const float area = 0.5f * glm::length(glm::cross(b.position - a.position, c.position - a.position));
        if (area < 1e-6f)
            continue;
        const int layer = int(a.layer + 0.5f);
        const int mat = int(a.material + 0.5f);
        const glm::vec3 corners[3] = {a.position + data.origin, b.position + data.origin, c.position + data.origin};
        tri = corners;
        if (mat == int(Material::Terrain)) {
            const int pair = int(a.uv.x + 0.5f);
            add(layer, area, 1.0f);
            add(pair % 256, area, 1.0f);
            add(pair / 256, area, 1.0f);
            continue;
        }
        if (mat == int(Material::Rock) || (mat == int(Material::Plain) && std::abs(a.uv.y + 1.0f) < 2e-3f)) {
            add(layer, area, 1.0f);
            continue;
        }
        const glm::vec2 e1 = b.uv - a.uv, e2 = c.uv - a.uv;
        const float uvArea = 0.5f * std::abs(e1.x * e2.y - e1.y * e2.x);
        const float d = std::sqrt(uvArea / area);
        if (!(d > 0.0f) || d > 1e4f)
            continue;
        add(layer, area, d);
        if (mat == int(Material::Skin))
            add(layer + 1, area, d); // its detail layer
    }
    std::vector<LayerDensity> out;
    out.reserve(acc.size());
    for (const auto& [l, a] : acc) {
        const float mean = float(a.weighted / std::max(a.area, 1e-12));
        out.push_back({uint16_t(l), std::min(a.max, mean * 4.0f), a.lo, a.hi});
    }
    return out;
}

std::unique_ptr<PreparedUpload> prepareMeshUploadInRoom(const MeshData& data)
{
    if (data.indices.empty())
        return nullptr;
    std::shared_lock lock(uploaderLock());
    return g_uploader ? g_uploader->prepareInRoom(data) : nullptr;
}

bool meshUploadsPrepared()
{
    std::shared_lock lock(uploaderLock());
    return g_uploader && g_uploader->preparesUploads();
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
    m_gpuBytes = data.indices.empty() ? 0 : gpuBytesOf(data);
    addLive(this, data.indices.size(), m_gpuBytes);
    m_layerDensity = layerDensities(data);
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
    m_gpuBytes = data.indices.empty() ? 0 : gpuBytesOf(data);
    addLive(this, data.indices.size(), m_gpuBytes);
    if (!g_uploader)
        throw std::logic_error("Create the renderer before making meshes");
    if (prepared && prepared->hasLayerDensity)
        m_layerDensity = std::move(prepared->layerDensity);
    else
        m_layerDensity = layerDensities(data);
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
