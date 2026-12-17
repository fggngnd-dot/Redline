#pragma once
#include "redline/GL.h"
#include <cstdint>
#include <glm/vec3.hpp>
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

// Geometry stored on the GPU, ready to draw.
class Mesh {
public:
    explicit Mesh(const MeshData& data);
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void draw() const;
    const Bounds& bounds() const { return m_bounds; }
    const glm::vec3& origin() const { return m_origin; }
    size_t vertexCount() const { return m_vertexCount; }
    size_t triangleCount() const { return m_indexCount / 3; }

private:
    GLuint m_vao = 0, m_vbo = 0, m_ibo = 0;
    GLsizei m_indexCount = 0;
    size_t m_vertexCount = 0;
    Bounds m_bounds;
    glm::vec3 m_origin{0.0f};
};

} // namespace redline
