#pragma once
// Drawing the armored trucks' rear doors (heists/ArmoredTrucks.h): each leaf on its
// swing-clear hinge, near and far detail, its little armoured window see-through.

#include "heists/ArmoredTrucks.h"

#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::heists {

class ArmoredView {
public:
    ArmoredView();
    void draw(const ArmoredTrucks& trucks, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out) const;

private:
    std::unique_ptr<redline::Mesh> m_door[2], m_glass[2], m_far[2];
};

} // namespace sandbox::heists
