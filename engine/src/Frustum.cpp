#include "redline/Frustum.h"
#include <glm/geometric.hpp>

namespace redline {

Frustum::Frustum(const glm::mat4& m)
{
    // Gribb & Hartmann: each plane is the 4th row of the matrix +/- another row.
    const glm::vec4 r0{m[0][0], m[1][0], m[2][0], m[3][0]};
    const glm::vec4 r1{m[0][1], m[1][1], m[2][1], m[3][1]};
    const glm::vec4 r2{m[0][2], m[1][2], m[2][2], m[3][2]};
    const glm::vec4 r3{m[0][3], m[1][3], m[2][3], m[3][3]};
    m_planes[0] = r3 + r0;
    m_planes[1] = r3 - r0;
    m_planes[2] = r3 + r1;
    m_planes[3] = r3 - r1;
    m_planes[4] = r3 + r2;
    m_planes[5] = r3 - r2;
    for (glm::vec4& p : m_planes)
        p /= glm::length(glm::vec3(p));
}

bool Frustum::intersects(const Bounds& b, bool ignoreNear) const
{
    if (!b.valid())
        return false;
    for (int i = 0; i < 6; ++i) {
        if (ignoreNear && i == 4)
            continue;
        const glm::vec4& p = m_planes[i];
        // The box corner furthest along the plane normal.
        const glm::vec3 v{p.x >= 0 ? b.max.x : b.min.x, p.y >= 0 ? b.max.y : b.min.y, p.z >= 0 ? b.max.z : b.min.z};
        if (glm::dot(glm::vec3(p), v) + p.w < 0.0f)
            return false;
    }
    return true;
}

int Frustum::classifySphere(const glm::vec3& center, float radius, bool ignoreNear) const
{
    int result = 1;
    for (int i = 0; i < 6; ++i) {
        if (ignoreNear && i == 4)
            continue;
        const float d = glm::dot(glm::vec3(m_planes[i]), center) + m_planes[i].w;
        if (d < -radius)
            return -1;
        if (d < radius)
            result = 0;
    }
    return result;
}

} // namespace redline
