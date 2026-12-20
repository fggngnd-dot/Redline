#pragma once
// Winter S3: draws the tracks in the snow (weather/SnowTracks) as decal cards
// round the camera, rebuilt only when the marks change or the camera moves on.

#include "weather/SnowTracks.h"

#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox::weather {

class SnowTrackView {
public:
    static constexpr size_t kMaxQuads = 5000;
    static constexpr float kRange = 115.0f; // decals fade out by 120 m anyway

    // `layer`: the snow track atlas (Surfaces::snowTracks); -1 draws nothing.
    void draw(const SnowTracks& tracks, int layer, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);

private:
    std::unique_ptr<redline::Mesh> m_mesh;
    std::vector<redline::Vertex> m_verts;
    glm::vec3 m_origin{0.0f};
    uint32_t m_version = ~0u;
    size_t m_quads = 0;
};

} // namespace sandbox::weather
