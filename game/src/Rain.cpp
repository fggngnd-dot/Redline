#include "Rain.h"

#include "Random.h"

#include <redline/MeshBuilder.h>

namespace sandbox {

redline::MeshData rainMesh(int drops)
{
    redline::MeshBuilder mb;
    Random rng(0x7a1aULL);
    const float mat = float(redline::Material::Rain);
    const glm::vec2 corners[4] = {{-1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    for (int d = 0; d < drops; ++d) {
        // Same spot for all four corners: the shader places and stretches it.
        const glm::vec3 at{rng.range(-18.0f, 18.0f), rng.range(-12.0f, 12.0f), rng.range(-18.0f, 18.0f)};
        const float showsFrom = rng.unit();
        uint32_t idx[4];
        for (int c = 0; c < 4; ++c)
            idx[c] = mb.vertex(redline::Vertex{at, {0.0f, 1.0f, 0.0f}, {showsFrom, 1.0f, 1.0f}, mat, corners[c], -1.0f});
        // Both windings: the streak turns to face the camera either way round.
        mb.addTriangle(idx[0], idx[1], idx[2]);
        mb.addTriangle(idx[0], idx[2], idx[3]);
        mb.addTriangle(idx[0], idx[2], idx[1]);
        mb.addTriangle(idx[0], idx[3], idx[2]);
    }
    redline::MeshData data = std::move(mb.data());
    data.bounds = {};
    data.bounds.include({-18.0f, -12.5f, -18.0f});
    data.bounds.include({18.0f, 12.5f, 18.0f});
    return data;
}

} // namespace sandbox
