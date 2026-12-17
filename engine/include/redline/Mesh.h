#pragma once
#include <cstdint>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace redline {

// What a surface is made of. The shader uses this to add detail such as
// windows on building walls or grain on asphalt.
enum class Material : uint32_t {
    Plain = 0,
    Facade = 1,   // building wall: gets procedural windows
    Asphalt = 2,  // road surface
    Concrete = 3, // sidewalks, kerbs
    Foliage = 4,  // trees, grass
    Glass = 5,    // glass towers: reflective curtain wall
    Emissive = 6, // light sources, glows
    Interior = 7, // indoor surfaces: lit by room lights, not the sun
};

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec3 color; // sRGB, 0..1
    float material;  // a Material value
};

struct Bounds {
    glm::vec3 min{1e30f};
    glm::vec3 max{-1e30f};
    void include(const glm::vec3& p);
    bool valid() const { return min.x <= max.x; }
};

// CPU-side geometry: build it, then upload it as a Mesh.
//
// Vertex positions are relative to `origin`. Keeping each chunk's numbers
// small (a few hundred metres at most) keeps them precise even far from the
// centre of a big map. `bounds` is always in world space.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Bounds bounds;
    glm::vec3 origin{0.0f};

    // Re-expresses every vertex relative to a new origin (same world positions).
    void rebase(const glm::vec3& newOrigin);
    bool empty() const { return indices.empty(); }
};

// A mesh's copy on the graphics card. Each renderer (Direct3D 12, OpenGL)
// has its own kind; only that renderer looks inside.
class GpuMesh {
public:
    virtual ~GpuMesh() = default;
};

// Something that can put geometry on the graphics card: the running renderer.
class MeshUploader {
public:
    virtual ~MeshUploader() = default;
    virtual std::unique_ptr<GpuMesh> upload(const MeshData& data) = 0;
};

// The renderer calls this when it starts (and with nullptr when it stops).
// Every Mesh made after that goes to it. Meshes must be made and destroyed
// on the main thread, while the renderer exists.
void setMeshUploader(MeshUploader* uploader);

// Geometry stored on the GPU, ready to draw.
class Mesh {
public:
    explicit Mesh(const MeshData& data);
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    const GpuMesh* gpu() const { return m_gpu.get(); }
    const Bounds& bounds() const { return m_bounds; }
    const glm::vec3& origin() const { return m_origin; }
    size_t vertexCount() const { return m_vertexCount; }
    size_t triangleCount() const { return m_indexCount / 3; }

private:
    std::unique_ptr<GpuMesh> m_gpu;
    size_t m_indexCount = 0;
    size_t m_vertexCount = 0;
    Bounds m_bounds;
    glm::vec3 m_origin{0.0f};
};

} // namespace redline
