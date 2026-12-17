#pragma once
#include "redline/Mesh.h"

#include <glm/mat3x3.hpp>
#include <vector>

namespace redline {

// One cross-section of a loft (see MeshBuilder::loft).
struct LoftRing {
    glm::vec3 center{0.0f};
    float ra = 0.0f;           // radius along the loft's first side axis
    float rb = 0.0f;           // radius along its second side axis
    glm::vec3 color{1.0f};
};

// Helps build geometry: boxes and flat quads for buildings, and smooth
// rounded shapes (lofts, ellipsoids, cylinders) for people and props.
class MeshBuilder {
public:
    // The texture set painted on everything added from now on (-1 = none).
    // Flat shapes (box, quad, triangle) get texture coordinates in metres,
    // laid flat on each face, so a texture keeps its real-world size
    // whatever the shape. Walls run left-to-right and bottom-to-top.
    int texture = -1;
    // Shifts the texture along a face (metres), e.g. to line up bricks with a window.
    glm::vec2 textureOffset{0.0f};

    // Texture coordinates (metres) for a point on a surface facing `normal`.
    static glm::vec2 planarUV(const glm::vec3& p, const glm::vec3& normal);

    // Axis-aligned box from min corner to max corner.
    // skipBottom leaves out the face you'd never see (e.g. a building's floor).
    void box(const glm::vec3& min, const glm::vec3& max, const glm::vec3& color, Material material,
             bool skipBottom = true);

    // Flat, upward-facing rectangle at height y.
    void quadXZ(float x0, float z0, float x1, float z1, float y, const glm::vec3& color, Material material);

    // Any four corners, given counter-clockwise when seen from the front.
    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
              const glm::vec3& color, Material material);

    // A single triangle, counter-clockwise when seen from the front.
    void triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& color,
                  Material material);

    // A smooth tube through a series of elliptical cross-sections, like a
    // limb, a torso or a bottle. Each ring's points are
    //   center + cos(t) * ra * sideA + sin(t) * rb * sideB.
    // Normals are smoothed, so it shades as one rounded surface. The ends
    // are closed unless capStart / capEnd is false.
    void loft(const std::vector<LoftRing>& rings, const glm::vec3& sideA, const glm::vec3& sideB, int segments,
              Material material, bool capStart = true, bool capEnd = true);

    // A smooth ellipsoid (a sphere when all radii match).
    void ellipsoid(const glm::vec3& center, const glm::vec3& radii, const glm::vec3& color, Material material,
                   int segments = 20, int rings = 14);

    // An upright cylinder standing on `base`.
    void cylinder(const glm::vec3& base, float radius, float height, const glm::vec3& color, Material material,
                  int segments = 24, bool capBottom = true, bool capTop = true);

    // Adds finished geometry (e.g. a loaded model), moved by a rotation and offset.
    void append(const MeshData& data, const glm::mat3& rotation, const glm::vec3& offset);
    // Adds one vertex / one triangle by hand (indices count from the first vertex of the whole mesh).
    uint32_t vertex(const Vertex& v);
    void addTriangle(uint32_t a, uint32_t b, uint32_t c) { m_data.indices.insert(m_data.indices.end(), {a, b, c}); }

    // Moves every vertex added after `firstVertex` by a rotation and offset.
    void transformFrom(size_t firstVertex, const glm::mat3& rotation, const glm::vec3& offset);
    size_t vertexCount() const { return m_data.vertices.size(); }

    const MeshData& data() const { return m_data; }
    MeshData& data() { return m_data; }

private:
    MeshData m_data;
};

} // namespace redline
