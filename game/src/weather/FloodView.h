#pragma once

// Drawing flash floods (storm damage SD4): the water lying on the flood grid as
// one moving sheet (a mesh whose corners follow the water's surface, coloured by
// its silt and depth and carrying the current for the shader to streak), and the
// manhole lids the surcharged sewers have pushed off.

#include "weather/Floods.h"
#include "weather/StormDamage.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace sandbox::weather {

class FloodView {
public:
    FloodView();
    ~FloodView();
    // Rebuilds the sheet when the water has moved (a dozen or so times a second).
    void update(const FloodField& flood, float dt);
    // `messes`: the storm's leftovers (manholes still open after the water's gone get their lid
    // lying beside the hole until a crew puts it back).
    void draw(const FloodField& flood, const std::vector<StormDamage::Mess>& messes, const glm::vec3& viewPos,
              std::vector<redline::MeshInstance>& out);
    // Metres of the sheet showing (for tests and the dev overlay).
    int wetCorners() const { return m_wetCorners; }

private:
    std::unique_ptr<redline::Mesh> m_sheet;
    std::unique_ptr<redline::Mesh> m_lid, m_hole;
    std::vector<redline::Vertex> m_verts;
    redline::Bounds m_bounds;
    glm::vec2 m_origin{0.0f};
    uint32_t m_version = ~0u;
    float m_since = 1.0f;
    int m_wetCorners = 0;
};

} // namespace sandbox::weather
