#pragma once
// The ice as geometry (winter S5): one square of the map at a time, shared by
// what's drawn (weather/LakeIceView) and what's walked and driven on (the
// collision Simulation keeps round the player). The top follows the ice's
// ragged edge and its holes (marching squares over thicknessAt), stands a
// little proud of the water (it floats ~9/10 under), carries the snow on it
// and the heaped shelf ice along exposed shores; the broken edge drops down
// below the waterline; loose pancakes float outside it.

#include "weather/LakeIce.h"

#include <redline/Mesh.h>

#include <cstdint>

namespace sandbox::weather {

struct IceChunkMesh {
    redline::MeshData data;    // positions relative to data.origin (the square's low corner, at y 0)
    size_t topIndices = 0;     // the first this many indices are the top (what you stand on)
    uint64_t signature = 0;    // changes when what was built would look different
    bool empty() const { return data.indices.empty(); }
};

// The square [origin, origin + size) sampled every `step` metres. `pancakes`:
// also the loose pancake ice floating off the edge (close to the camera only).
// `topOnly`: just the top, no edges or pancakes (collision).
void buildIceChunk(const LakeIce& ice, glm::vec2 origin, float size, float step, bool pancakes, bool topOnly, IceChunkMesh& out);

// Spring S9: one floe of broken river ice into `d` (positions relative to
// d.origin): an irregular slab `radius` m across and `thick` m deep, its top
// at `top`, tipped `tilt` radians about a horizontal axis at `axisYaw`
// (rafted up on its neighbours in a jam). Grey, candled, rotting ice
// (`rot` 0..1), a crust of white where snow froze on.
void appendFloe(redline::MeshData& d, glm::vec2 local, float top, float radius, float thick, float yaw, float tilt, float axisYaw,
                float rot, uint32_t seed);

} // namespace sandbox::weather
