#pragma once
// Falling rain (look step 12): one mesh of raindrop streaks that the vertex
// shaders drop with the wind through a box round the camera (Material::Rain).
// Drawn as one see-through instance at the camera while it rains.

#include <redline/Mesh.h>

namespace sandbox {

// `drops` streaks scattered through the box the shaders use (36 x 24 x 36 m).
// Each drop has its own "shows from" level, so lighter rain draws fewer.
redline::MeshData rainMesh(int drops);

} // namespace sandbox
