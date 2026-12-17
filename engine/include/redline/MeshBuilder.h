#pragma once
#include "redline/Mesh.h"

namespace redline {

// Helps build geometry out of simple shapes (boxes and flat quads).
class MeshBuilder {
public:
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

    const MeshData& data() const { return m_data; }
    MeshData& data() { return m_data; }

private:
    MeshData m_data;
};

} // namespace redline
