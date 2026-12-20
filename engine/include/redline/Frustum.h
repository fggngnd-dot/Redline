#pragma once
#include "redline/Mesh.h"
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

namespace redline {

// The six planes of a camera's view volume. Used to skip drawing things that
// are off screen ("frustum culling").
class Frustum {
public:
    Frustum() = default;
    // Builds the planes from a projection * view matrix.
    explicit Frustum(const glm::mat4& viewProj);

    // False only if the box is certainly outside. With ignoreNear, things in
    // front of the near plane still count as inside (the shadow pass wants that).
    bool intersects(const Bounds& box, bool ignoreNear = false) const;
    // A sphere: -1 entirely outside, 0 partly inside, 1 entirely inside.
    int classifySphere(const glm::vec3& center, float radius, bool ignoreNear = false) const;

private:
    // left, right, bottom, top, near, far; each as (normal, distance).
    glm::vec4 m_planes[6]{};
};

} // namespace redline
