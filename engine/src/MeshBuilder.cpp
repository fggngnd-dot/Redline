#include "redline/MeshBuilder.h"
#include <glm/geometric.hpp>

namespace redline {

void MeshBuilder::quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                       const glm::vec3& color, Material material)
{
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const auto base = uint32_t(m_data.vertices.size());
    const float mat = float(material);
    for (const glm::vec3& p : {a, b, c, d}) {
        m_data.vertices.push_back({p, n, color, mat});
        m_data.bounds.include(p);
    }
    m_data.indices.insert(m_data.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshBuilder::triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& color,
                           Material material)
{
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const auto base = uint32_t(m_data.vertices.size());
    const float mat = float(material);
    for (const glm::vec3& p : {a, b, c}) {
        m_data.vertices.push_back({p, n, color, mat});
        m_data.bounds.include(p);
    }
    m_data.indices.insert(m_data.indices.end(), {base, base + 1, base + 2});
}

void MeshBuilder::quadXZ(float x0, float z0, float x1, float z1, float y, const glm::vec3& color, Material material)
{
    // Counter-clockwise seen from above (+Y), so the normal points up.
    quad({x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {x0, y, z0}, color, material);
}

void MeshBuilder::box(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& color, Material material,
                      bool skipBottom)
{
    const glm::vec3 p000{lo.x, lo.y, lo.z}, p100{hi.x, lo.y, lo.z}, p010{lo.x, hi.y, lo.z}, p110{hi.x, hi.y, lo.z};
    const glm::vec3 p001{lo.x, lo.y, hi.z}, p101{hi.x, lo.y, hi.z}, p011{lo.x, hi.y, hi.z}, p111{hi.x, hi.y, hi.z};

    quad(p001, p101, p111, p011, color, material); // +Z
    quad(p100, p000, p010, p110, color, material); // -Z
    quad(p101, p100, p110, p111, color, material); // +X
    quad(p000, p001, p011, p010, color, material); // -X
    quad(p011, p111, p110, p010, color, material); // +Y (top)
    if (!skipBottom)
        quad(p000, p100, p101, p001, color, material); // -Y
}

} // namespace redline
