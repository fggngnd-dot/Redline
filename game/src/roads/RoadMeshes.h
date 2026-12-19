#pragma once
// The expressways, tollways and highways as things you can drive on (R2,
// first pass): pavement with lane lines, a median wall, embankment sides,
// and slabs, barriers and piers where a road is up on a viaduct or bridge.
// Each chunk builds the route segments that start inside it.

#include <redline/MeshBuilder.h>

namespace sandbox {
class World;
}

namespace sandbox::roads {

// layer: 0 detailed, 1 mid, 2 far (WorldMeshes.h ChunkLayer). forCollision
// leaves out the paint.
void routeGeometry(redline::MeshBuilder& mb, const World& world, int chunkX, int chunkZ, int layer, bool forCollision);

} // namespace sandbox::roads
